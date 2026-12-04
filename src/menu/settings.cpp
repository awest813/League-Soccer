#include "settings.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "../main.hpp"
#include "onthepitch/humanspeed.hpp"
#include "onthepitch/playercontrolsettings.hpp"
#include "pagefactory.hpp"
#include "utils/localization.hpp"

namespace {

constexpr unsigned long kMenuSmokeSettingsQuitDelay_ms = 500;
constexpr float kControllerDiagramAspectRatio = 128.0f / 148.0f;
constexpr float kControllerDiagramHeight = 30.0f;

bool MenuSmokeSettingsEnabled() {
  return GetConfiguration()->GetBool("menu_smoke_test_settings", false);
}

std::string MenuSmokeSettingsRoute() {
  return GetConfiguration()->Get("menu_smoke_test_settings_route", "");
}

IHIDevice* GetControllerIfAvailable(int controllerID) {
  const std::vector<IHIDevice*>& controllers = GetControllers();
  if (controllerID < 0 || controllerID >= static_cast<int>(controllers.size())) {
    return nullptr;
  }
  return controllers.at(controllerID);
}

HIDGamepad* GetGamepadIfAvailable(int controllerID) {
  IHIDevice* controller = GetControllerIfAvailable(controllerID);
  if (!controller || controller->GetDeviceType() != e_HIDeviceType_Gamepad) {
    return nullptr;
  }
  return static_cast<HIDGamepad*>(controller);
}

std::string HumanSpeedValueText(float speed, float defaultSpeed) {
  const int percentage = static_cast<int>(std::round(speed / defaultSpeed * 100.0f));
  std::ostringstream value;
  value << percentage << "% (" << std::fixed << std::setprecision(1) << speed << " m/s)";
  return value.str();
}

std::string AssistanceValueText(float value) {
  const int percent = static_cast<int>(std::round(value * 100.0f));
  if (percent <= 0) {
    return Localization::GetInstance().Translate("gameplay_assist_manual");
  } else if (percent < 40) {
    return TRF("gameplay_assist_semi", {std::to_string(percent)});
  } else if (percent < 90) {
    return TRF("gameplay_assist_assisted", {std::to_string(percent)});
  } else {
    return TRF("gameplay_assist_full", {std::to_string(percent)});
  }
}

std::string AgilityValueText(float value) {
  const int percent = static_cast<int>(std::round(value * 100.0f));
  const float mult = 0.75f + value * 0.5f;
  std::ostringstream ss;
  ss << percent << "% (" << std::fixed << std::setprecision(2) << mult << "x)";
  return ss.str();
}

std::string AccelerationValueText(float value) {
  const int percent = static_cast<int>(std::round(value * 100.0f));
  const float mult = 0.50f + value * 1.0f;
  std::ostringstream ss;
  ss << percent << "% (" << std::fixed << std::setprecision(2) << mult << "x)";
  return ss.str();
}

// SDL names non-character keys in English ("Left Shift"); translate those.
// Letters and digits keep SDL's name, which follows the active layout.
std::string KeyDisplayName(SDL_Keycode key) {
  static const std::pair<SDL_Keycode, const char*> kNamedKeys[] = {
      {SDLK_UP, "key_up"},
      {SDLK_RIGHT, "key_right"},
      {SDLK_DOWN, "key_down"},
      {SDLK_LEFT, "key_left"},
      {SDLK_SPACE, "key_space"},
      {SDLK_RETURN, "key_enter"},
      {SDLK_BACKSPACE, "key_backspace"},
      {SDLK_TAB, "key_tab"},
      {SDLK_ESCAPE, "key_escape"},
      {SDLK_DELETE, "key_delete"},
      {SDLK_INSERT, "key_insert"},
      {SDLK_HOME, "key_home"},
      {SDLK_END, "key_end"},
      {SDLK_PAGEUP, "key_page_up"},
      {SDLK_PAGEDOWN, "key_page_down"},
      {SDLK_LSHIFT, "key_left_shift"},
      {SDLK_RSHIFT, "key_right_shift"},
      {SDLK_LCTRL, "key_left_ctrl"},
      {SDLK_RCTRL, "key_right_ctrl"},
      {SDLK_LALT, "key_left_alt"},
      {SDLK_RALT, "key_right_alt"},
      {SDLK_CAPSLOCK, "key_caps_lock"},
  };
  for (const auto& named : kNamedKeys) {
    if (named.first == key)
      return TR(named.second);
  }
  const std::string name = SDL_GetKeyName(key);
  const std::string keypadPrefix = "Keypad ";
  if (name.compare(0, keypadPrefix.size(), keypadPrefix) == 0)
    return TRF("key_keypad", {name.substr(keypadPrefix.size())});
  return name;
}

Gui2Caption* AddSettingsNotice(Gui2Page* page, Gui2WindowManager* windowManager,
                               const std::string& name, float yPercent,
                               const std::string& caption) {
  Gui2Caption* notice = new Gui2Caption(windowManager, name, 15, yPercent, 70, 3, caption);
  page->AddView(notice);
  notice->SetPosition(50 - notice->GetTextWidthPercent() * 0.5, yPercent);
  notice->Show();
  return notice;
}

// Shrinks a settings panel to end just below the grid it holds: a fixed
// 70%-tall panel left short pages such as Audio mostly empty.
void FitSettingsFrameToGrid(Gui2Frame* frame, Gui2Grid* grid) {
  float frameWidth, frameHeight, gridX, gridY, gridWidth, gridHeight;
  frame->GetSize(frameWidth, frameHeight);
  grid->GetPosition(gridX, gridY);
  grid->GetSize(gridWidth, gridHeight);
  frame->SetSize(frameWidth, std::min(frameHeight, gridY + gridHeight + 3.0f));
}

Gui2Button* AddSettingsBackButton(Gui2Page* page, Gui2WindowManager* windowManager,
                                  const std::string& name, float yPercent = 78.0f) {
  Gui2Button* backButton = new Gui2Button(windowManager, name, 38, yPercent, 24, 3,
                                          Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([page](...) { page->GoBack(); });
  page->AddView(backButton);
  backButton->Show();
  return backButton;
}

}  // namespace

SettingsPage::SettingsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  Gui2Frame* settingsFrame = new Gui2Frame(windowManager, "frame_settings", 15, 15, 70, 70, true);
  this->AddView(settingsFrame);
  settingsFrame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings", 2, 2, 66, 3,
                                       Localization::GetInstance().Translate("settings_title"));
  settingsFrame->AddView(title);
  title->Show();

  Gui2Button* buttonGameplay =
      new Gui2Button(windowManager, "button_gameplay", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("settings_gameplay"));
  Gui2Button* buttonCamera =
      new Gui2Button(windowManager, "button_camera", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("settings_camera"));
  Gui2Button* buttonController =
      new Gui2Button(windowManager, "button_controller", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("settings_controller"));
  Gui2Button* buttonGraphics =
      new Gui2Button(windowManager, "button_graphics", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("settings_graphics"));
  Gui2Button* buttonAudio = new Gui2Button(windowManager, "button_audio", 0, 0, 30, 4,
                                           Localization::GetInstance().Translate("settings_audio"));
  Gui2Button* buttonLanguage =
      new Gui2Button(windowManager, "button_language", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("settings_language"));
  Gui2Button* buttonBack = new Gui2Button(windowManager, "button_settings_back", 0, 0, 30, 4,
                                          Localization::GetInstance().Translate("action_back"));

  buttonGameplay->sig_OnClick.connect([this](...) { GoGameplay(); });
  buttonCamera->sig_OnClick.connect([this](...) { GoCamera(); });
  buttonController->sig_OnClick.connect([this](...) { GoController(); });
  buttonGraphics->sig_OnClick.connect([this](...) { GoGraphics(); });
  buttonAudio->sig_OnClick.connect([this](...) { GoAudio(); });
  buttonLanguage->sig_OnClick.connect([this](...) { GoLanguage(); });
  buttonBack->sig_OnClick.connect([this](...) { GoBack(); });

  Gui2Grid* grid = new Gui2Grid(windowManager, "settingsgrid", 2, 8, 66, 58);

  grid->AddView(buttonGameplay, 0, 0);
  // CAMERA sits directly below GAMEPLAY as the second entry.
  grid->AddView(buttonCamera, 1, 0);
  grid->AddView(buttonController, 2, 0);
  grid->AddView(buttonGraphics, 3, 0);
  grid->AddView(buttonAudio, 4, 0);
  grid->AddView(buttonLanguage, 5, 0);
  grid->AddView(buttonBack, 6, 0);

  grid->UpdateLayout(0.5);

  settingsFrame->AddView(grid);
  FitSettingsFrameToGrid(settingsFrame, grid);
  grid->Show();

  buttonGameplay->SetFocus();

  this->Show();
}

SettingsPage::~SettingsPage() {}

void SettingsPage::Process() {
  Gui2Page::Process();

  if (!autoAdvanceTriggered && MenuSmokeSettingsEnabled() &&
      EnvironmentManager::GetInstance().GetTime_ms() >=
          pageCreatedTime_ms + kMenuSmokeSettingsQuitDelay_ms) {
    autoAdvanceTriggered = true;
    const std::string route = MenuSmokeSettingsRoute();
    if (route == "gameplay") {
      printf("[menu-smoke] Settings page reached, opening Gameplay\n");
      GoGameplay();
      return;
    }
    if (route == "graphics") {
      printf("[menu-smoke] Settings page reached, opening Graphics\n");
      GoGraphics();
      return;
    }
    if (route == "audio") {
      printf("[menu-smoke] Settings page reached, opening Audio\n");
      GoAudio();
      return;
    }
    printf("[menu-smoke] Settings page reached successfully\n");
    GetMenuTask()->QuitGame();
  }
}

void SettingsPage::GoGameplay() {
  CreatePage(e_PageID_Gameplay);
}

// Opens the same CameraPage the in-game menu uses, so both entry points share one
// implementation and one saved camera configuration. Back returns here via the
// page path.
void SettingsPage::GoCamera() {
  CreatePage(e_PageID_Camera);
}

void SettingsPage::GoController() {
  CreatePage(e_PageID_Controller);
}

void SettingsPage::GoGraphics() {
  CreatePage(e_PageID_Graphics);
}

void SettingsPage::GoAudio() {
  CreatePage(e_PageID_Audio);
}

void SettingsPage::GoLanguage() {
  CreatePage(e_PageID_Language);
}

// GAMEPLAY MENU

// Seven sliders per column fill the grid with room for 7%-tall rows, which
// keeps their labels and values readable.
constexpr float kGameplaySliderHeight = 7.0f;

GameplayPage::GameplayPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  Gui2Frame* frame = new Gui2Frame(windowManager, "frame_settings_gameplay", 10, 4, 80, 92, true);

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_gameplay", 2, 2, 76, 3,
                                       TR("gameplay_title"));
  frame->AddView(title);
  title->Show();

  slider_ShortPass_AutoDirection =
      new Gui2Slider(windowManager, "slider_shortpass_autodirection", 0, 0, 36,
                     kGameplaySliderHeight, TR("gameplay_short_pass_direction"));
  slider_ShortPass_AutoDirection->AddHelperValue(
      Vector3(80, 80, 250), TR("settings_factory_default"), _default_ShortPass_AutoDirection);
  slider_ShortPass_AutoDirection->SetValue(GetConfiguration()->GetReal(
      "gameplay_shortpass_autodirection", _default_ShortPass_AutoDirection));

  slider_ShortPass_AutoPower =
      new Gui2Slider(windowManager, "slider_shortpass_autopower", 0, 0, 36, kGameplaySliderHeight,
                     TR("gameplay_short_pass_power"));
  slider_ShortPass_AutoPower->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                             _default_ShortPass_AutoPower);
  slider_ShortPass_AutoPower->SetValue(
      GetConfiguration()->GetReal("gameplay_shortpass_autopower", _default_ShortPass_AutoPower));

  slider_ThroughPass_AutoDirection =
      new Gui2Slider(windowManager, "slider_throughpass_autodirection", 0, 0, 36,
                     kGameplaySliderHeight, TR("gameplay_through_pass_direction"));
  slider_ThroughPass_AutoDirection->AddHelperValue(
      Vector3(80, 80, 250), TR("settings_factory_default"), _default_ThroughPass_AutoDirection);
  slider_ThroughPass_AutoDirection->SetValue(GetConfiguration()->GetReal(
      "gameplay_throughpass_autodirection", _default_ThroughPass_AutoDirection));

  slider_ThroughPass_AutoPower =
      new Gui2Slider(windowManager, "slider_throughpass_autopower", 0, 0, 36, kGameplaySliderHeight,
                     TR("gameplay_through_pass_power"));
  slider_ThroughPass_AutoPower->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                               _default_ThroughPass_AutoPower);
  slider_ThroughPass_AutoPower->SetValue(GetConfiguration()->GetReal(
      "gameplay_throughpass_autopower", _default_ThroughPass_AutoPower));

  slider_HighPass_AutoDirection =
      new Gui2Slider(windowManager, "slider_highpass_autodirection", 0, 0, 36,
                     kGameplaySliderHeight, TR("gameplay_high_pass_direction"));
  slider_HighPass_AutoDirection->AddHelperValue(
      Vector3(80, 80, 250), TR("settings_factory_default"), _default_HighPass_AutoDirection);
  slider_HighPass_AutoDirection->SetValue(GetConfiguration()->GetReal(
      "gameplay_highpass_autodirection", _default_HighPass_AutoDirection));

  slider_HighPass_AutoPower = new Gui2Slider(windowManager, "slider_highpass_autopower", 0, 0, 36,
                                             kGameplaySliderHeight, TR("gameplay_high_pass_power"));
  slider_HighPass_AutoPower->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                            _default_HighPass_AutoPower);
  slider_HighPass_AutoPower->SetValue(
      GetConfiguration()->GetReal("gameplay_highpass_autopower", _default_HighPass_AutoPower));

  slider_Shot_AutoDirection = new Gui2Slider(windowManager, "slider_shot_autodirection", 0, 0, 36,
                                             kGameplaySliderHeight, TR("gameplay_shot_direction"));
  slider_Shot_AutoDirection->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                            _default_Shot_AutoDirection);
  slider_Shot_AutoDirection->SetValue(
      GetConfiguration()->GetReal("gameplay_shot_autodirection", _default_Shot_AutoDirection));

  slider_Agility = new Gui2Slider(windowManager, "slider_agility", 0, 0, 36, kGameplaySliderHeight,
                                  TR("gameplay_human_agility"));
  slider_Agility->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                 _default_AgilityFactor);
  slider_Agility->SetValue(
      GetConfiguration()->GetReal("gameplay_agilityfactor", _default_AgilityFactor));

  slider_Acceleration = new Gui2Slider(windowManager, "slider_acceleration", 0, 0, 36,
                                       kGameplaySliderHeight, TR("gameplay_human_acceleration"));
  slider_Acceleration->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                      _default_AccelerationFactor);
  slider_Acceleration->SetValue(
      GetConfiguration()->GetReal("gameplay_accelerationfactor", _default_AccelerationFactor));

  slider_SlowDribbleSpeed =
      new Gui2Slider(windowManager, "slider_human_slowdribblespeed", 0, 0, 36,
                     kGameplaySliderHeight, TR("gameplay_human_slow_dribble_speed"));
  slider_SlowDribbleSpeed->SetQuantization(HumanSpeedSliderSteps(HumanSpeedType::SlowDribble));
  slider_SlowDribbleSpeed->AddHelperValue(
      Vector3(80, 80, 250), TR("settings_factory_default"),
      HumanSpeedSliderFromSpeed(kDefaultHumanSlowDribbleSpeed, HumanSpeedType::SlowDribble));
  slider_SlowDribbleSpeed->SetValue(HumanSpeedSliderFromSpeed(
      ReadConfiguredHumanSpeed(*GetConfiguration(), HumanSpeedType::SlowDribble),
      HumanSpeedType::SlowDribble));

  slider_RunSpeed = new Gui2Slider(windowManager, "slider_human_runspeed", 0, 0, 36,
                                   kGameplaySliderHeight, TR("gameplay_human_run_speed"));
  slider_RunSpeed->SetQuantization(HumanSpeedSliderSteps(HumanSpeedType::Run));
  slider_RunSpeed->AddHelperValue(
      Vector3(80, 80, 250), TR("settings_factory_default"),
      HumanSpeedSliderFromSpeed(kDefaultHumanRunSpeed, HumanSpeedType::Run));
  slider_RunSpeed->SetValue(HumanSpeedSliderFromSpeed(
      ReadConfiguredHumanSpeed(*GetConfiguration(), HumanSpeedType::Run), HumanSpeedType::Run));

  slider_SprintSpeed = new Gui2Slider(windowManager, "slider_human_sprintspeed", 0, 0, 36,
                                      kGameplaySliderHeight, TR("gameplay_human_sprint_speed"));
  slider_SprintSpeed->SetQuantization(HumanSpeedSliderSteps(HumanSpeedType::Sprint));
  slider_SprintSpeed->AddHelperValue(
      Vector3(80, 80, 250), TR("settings_factory_default"),
      HumanSpeedSliderFromSpeed(kDefaultHumanSprintSpeed, HumanSpeedType::Sprint));
  slider_SprintSpeed->SetValue(HumanSpeedSliderFromSpeed(
      ReadConfiguredHumanSpeed(*GetConfiguration(), HumanSpeedType::Sprint),
      HumanSpeedType::Sprint));

  slider_PlayerSwitchMode =
      new Gui2Slider(windowManager, "slider_player_switch_mode", 0, 0, 36, kGameplaySliderHeight,
                     TR("gameplay_player_switch_assisted"));
  slider_PlayerSwitchMode->SetQuantization(2);
  slider_PlayerSwitchMode->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                          0.0f);
  slider_PlayerSwitchMode->SetValue(
      PlayerSwitchModeToSlider(ReadConfiguredPlayerSwitchMode(*GetConfiguration())));

  slider_Quantization = new Gui2Slider(windowManager, "slider_quantization", 0, 0, 36,
                                       kGameplaySliderHeight, TR("gameplay_input_quantization"));
  slider_Quantization->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                      _default_QuantizedDirectionBias);
  slider_Quantization->SetValue(GetConfiguration()->GetReal("gameplay_quantizeddirectionbias",
                                                            _default_QuantizedDirectionBias));

  // Initialize and connect dynamic caption updaters
  UpdateAssistanceCaptions();
  UpdatePhysicsCaptions();
  UpdateHumanSpeedCaptions();
  UpdatePlayerSwitchCaption();
  UpdateQuantizationCaption();

  slider_ShortPass_AutoDirection->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });
  slider_ShortPass_AutoPower->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });
  slider_ThroughPass_AutoDirection->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });
  slider_ThroughPass_AutoPower->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });
  slider_HighPass_AutoDirection->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });
  slider_HighPass_AutoPower->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });
  slider_Shot_AutoDirection->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateAssistanceCaptions(); });

  slider_Agility->sig_OnChange.connect([this](Gui2Slider*) { UpdatePhysicsCaptions(); });
  slider_Acceleration->sig_OnChange.connect([this](Gui2Slider*) { UpdatePhysicsCaptions(); });
  slider_SlowDribbleSpeed->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdateHumanSpeedCaptions(); });
  slider_RunSpeed->sig_OnChange.connect([this](Gui2Slider*) { UpdateHumanSpeedCaptions(); });
  slider_SprintSpeed->sig_OnChange.connect([this](Gui2Slider*) { UpdateHumanSpeedCaptions(); });
  slider_PlayerSwitchMode->sig_OnChange.connect(
      [this](Gui2Slider*) { UpdatePlayerSwitchCaption(); });
  slider_Quantization->sig_OnChange.connect([this](Gui2Slider*) { UpdateQuantizationCaption(); });

  Gui2Caption* assistanceHeader = new Gui2Caption(windowManager, "caption_gameplay_assistance", 2,
                                                  6, 36, 3, TR("gameplay_assistance_header"));
  Gui2Caption* humanControlHeader =
      new Gui2Caption(windowManager, "caption_gameplay_human_control", 40, 6, 36, 3,
                      TR("gameplay_human_control_header"));
  frame->AddView(assistanceHeader);
  frame->AddView(humanControlHeader);
  assistanceHeader->Show();
  humanControlHeader->Show();

  Gui2Grid* gridMain = new Gui2Grid(windowManager, "grid_settings_gameplay", 2, 9.5, 76, 68);

  gridMain->AddView(slider_ShortPass_AutoDirection, 0, 0);
  gridMain->AddView(slider_ShortPass_AutoPower, 1, 0);
  gridMain->AddView(slider_ThroughPass_AutoDirection, 2, 0);
  gridMain->AddView(slider_ThroughPass_AutoPower, 3, 0);
  gridMain->AddView(slider_HighPass_AutoDirection, 4, 0);
  gridMain->AddView(slider_HighPass_AutoPower, 5, 0);
  gridMain->AddView(slider_Shot_AutoDirection, 6, 0);

  gridMain->AddView(slider_Agility, 0, 1);
  gridMain->AddView(slider_Acceleration, 1, 1);
  gridMain->AddView(slider_SlowDribbleSpeed, 2, 1);
  gridMain->AddView(slider_RunSpeed, 3, 1);
  gridMain->AddView(slider_SprintSpeed, 4, 1);
  gridMain->AddView(slider_PlayerSwitchMode, 5, 1);
  gridMain->AddView(slider_Quantization, 6, 1);

  gridMain->UpdateLayout(0.5);
  gridMain->Show();
  frame->AddView(gridMain);

  Gui2Button* buttonDefaults =
      new Gui2Button(windowManager, "button_settings_gameplay_defaults", 16, 80, 22, 3.5,
                     Localization::GetInstance().Translate("settings_reset_defaults"));
  buttonDefaults->sig_OnClick.connect([this](...) { SetDefaults(); });
  frame->AddView(buttonDefaults);
  buttonDefaults->Show();

  Gui2Button* backButton =
      new Gui2Button(windowManager, "button_settings_gameplay_back", 42, 80, 22, 3.5,
                     Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });
  frame->AddView(backButton);
  backButton->Show();

  frame->Show();
  this->AddView(frame);

  slider_ShortPass_AutoDirection->SetFocus();

  this->Show();
}

GameplayPage::~GameplayPage() {}

void GameplayPage::SetDefaults() {
  slider_ShortPass_AutoDirection->SetValue(_default_ShortPass_AutoDirection);
  slider_ShortPass_AutoPower->SetValue(_default_ShortPass_AutoPower);
  slider_ThroughPass_AutoDirection->SetValue(_default_ThroughPass_AutoDirection);
  slider_ThroughPass_AutoPower->SetValue(_default_ThroughPass_AutoPower);
  slider_HighPass_AutoDirection->SetValue(_default_HighPass_AutoDirection);
  slider_HighPass_AutoPower->SetValue(_default_HighPass_AutoPower);
  slider_Shot_AutoDirection->SetValue(_default_Shot_AutoDirection);

  slider_Agility->SetValue(_default_AgilityFactor);
  slider_Acceleration->SetValue(_default_AccelerationFactor);
  slider_SlowDribbleSpeed->SetValue(
      HumanSpeedSliderFromSpeed(kDefaultHumanSlowDribbleSpeed, HumanSpeedType::SlowDribble));
  slider_RunSpeed->SetValue(HumanSpeedSliderFromSpeed(kDefaultHumanRunSpeed, HumanSpeedType::Run));
  slider_SprintSpeed->SetValue(
      HumanSpeedSliderFromSpeed(kDefaultHumanSprintSpeed, HumanSpeedType::Sprint));
  slider_PlayerSwitchMode->SetValue(0.0f);
  slider_Quantization->SetValue(_default_QuantizedDirectionBias);

  UpdateAssistanceCaptions();
  UpdatePhysicsCaptions();
  UpdateHumanSpeedCaptions();
  UpdatePlayerSwitchCaption();
  UpdateQuantizationCaption();
}

void GameplayPage::UpdateAssistanceCaptions() {
  slider_ShortPass_AutoDirection->SetCaption(TR("gameplay_short_pass_direction"));
  slider_ShortPass_AutoDirection->SetValueText(
      AssistanceValueText(slider_ShortPass_AutoDirection->GetValue()));

  slider_ShortPass_AutoPower->SetCaption(TR("gameplay_short_pass_power"));
  slider_ShortPass_AutoPower->SetValueText(
      AssistanceValueText(slider_ShortPass_AutoPower->GetValue()));

  slider_ThroughPass_AutoDirection->SetCaption(TR("gameplay_through_pass_direction"));
  slider_ThroughPass_AutoDirection->SetValueText(
      AssistanceValueText(slider_ThroughPass_AutoDirection->GetValue()));

  slider_ThroughPass_AutoPower->SetCaption(TR("gameplay_through_pass_power"));
  slider_ThroughPass_AutoPower->SetValueText(
      AssistanceValueText(slider_ThroughPass_AutoPower->GetValue()));

  slider_HighPass_AutoDirection->SetCaption(TR("gameplay_high_pass_direction"));
  slider_HighPass_AutoDirection->SetValueText(
      AssistanceValueText(slider_HighPass_AutoDirection->GetValue()));

  slider_HighPass_AutoPower->SetCaption(TR("gameplay_high_pass_power"));
  slider_HighPass_AutoPower->SetValueText(
      AssistanceValueText(slider_HighPass_AutoPower->GetValue()));

  slider_Shot_AutoDirection->SetCaption(TR("gameplay_shot_direction"));
  slider_Shot_AutoDirection->SetValueText(
      AssistanceValueText(slider_Shot_AutoDirection->GetValue()));
}

void GameplayPage::UpdatePhysicsCaptions() {
  slider_Agility->SetCaption(TR("gameplay_human_agility"));
  slider_Agility->SetValueText(AgilityValueText(slider_Agility->GetValue()));

  slider_Acceleration->SetCaption(TR("gameplay_human_acceleration"));
  slider_Acceleration->SetValueText(AccelerationValueText(slider_Acceleration->GetValue()));
}

void GameplayPage::UpdateHumanSpeedCaptions() {
  slider_SlowDribbleSpeed->SetCaption(TR("gameplay_human_slow_dribble_speed"));
  slider_SlowDribbleSpeed->SetValueText(HumanSpeedValueText(
      HumanSpeedFromSlider(slider_SlowDribbleSpeed->GetValue(), HumanSpeedType::SlowDribble),
      kDefaultHumanSlowDribbleSpeed));
  slider_RunSpeed->SetCaption(TR("gameplay_human_run_speed"));
  slider_RunSpeed->SetValueText(
      HumanSpeedValueText(HumanSpeedFromSlider(slider_RunSpeed->GetValue(), HumanSpeedType::Run),
                          kDefaultHumanRunSpeed));
  slider_SprintSpeed->SetCaption(TR("gameplay_human_sprint_speed"));
  slider_SprintSpeed->SetValueText(HumanSpeedValueText(
      HumanSpeedFromSlider(slider_SprintSpeed->GetValue(), HumanSpeedType::Sprint),
      kDefaultHumanSprintSpeed));
}

void GameplayPage::UpdatePlayerSwitchCaption() {
  const PlayerSwitchMode mode = PlayerSwitchModeFromSlider(slider_PlayerSwitchMode->GetValue());
  slider_PlayerSwitchMode->SetCaption(TR("gameplay_player_switch"));
  slider_PlayerSwitchMode->SetValueText(mode == PlayerSwitchMode::FullyManual
                                            ? TR("gameplay_player_switch_manual_value")
                                            : TR("gameplay_player_switch_assisted_value"));
}

void GameplayPage::UpdateQuantizationCaption() {
  float val = slider_Quantization->GetValue();
  std::string label;
  if (val <= 0.05f) {
    label = TR("gameplay_quantization_analog");
  } else if (val >= 0.95f) {
    label = TR("gameplay_quantization_pes8");
  } else if (std::abs(val - 0.5f) <= 0.1f) {
    label = TR("gameplay_quantization_pes16");
  } else {
    label = std::to_string(static_cast<int>(std::round(val * 100.0f))) + "%";
  }
  slider_Quantization->SetCaption(TR("gameplay_input_quantization"));
  slider_Quantization->SetValueText(label);
}

void GameplayPage::Process() {
  Gui2Page::Process();

  if (!autoAdvanceTriggered && MenuSmokeSettingsEnabled() &&
      MenuSmokeSettingsRoute() == "gameplay" &&
      EnvironmentManager::GetInstance().GetTime_ms() >=
          pageCreatedTime_ms + kMenuSmokeSettingsQuitDelay_ms) {
    autoAdvanceTriggered = true;
    printf("[menu-smoke] Settings Gameplay page reached successfully\n");
    GetMenuTask()->QuitGame();
  }
}

void GameplayPage::Exit() {
  GetConfiguration()->Set("gameplay_shortpass_autodirection",
                          slider_ShortPass_AutoDirection->GetValue());
  GetConfiguration()->Set("gameplay_shortpass_autopower", slider_ShortPass_AutoPower->GetValue());

  GetConfiguration()->Set("gameplay_throughpass_autodirection",
                          slider_ThroughPass_AutoDirection->GetValue());
  GetConfiguration()->Set("gameplay_throughpass_autopower",
                          slider_ThroughPass_AutoPower->GetValue());

  GetConfiguration()->Set("gameplay_highpass_autodirection",
                          slider_HighPass_AutoDirection->GetValue());
  GetConfiguration()->Set("gameplay_highpass_autopower", slider_HighPass_AutoPower->GetValue());

  GetConfiguration()->Set("gameplay_shot_autodirection", slider_Shot_AutoDirection->GetValue());

  GetConfiguration()->Set("gameplay_agilityfactor", slider_Agility->GetValue());
  GetConfiguration()->Set("gameplay_accelerationfactor", slider_Acceleration->GetValue());
  GetConfiguration()->Set(
      HumanSpeedConfigKey(HumanSpeedType::SlowDribble),
      HumanSpeedFromSlider(slider_SlowDribbleSpeed->GetValue(), HumanSpeedType::SlowDribble));
  GetConfiguration()->Set(HumanSpeedConfigKey(HumanSpeedType::Run),
                          HumanSpeedFromSlider(slider_RunSpeed->GetValue(), HumanSpeedType::Run));
  GetConfiguration()->Set(
      HumanSpeedConfigKey(HumanSpeedType::Sprint),
      HumanSpeedFromSlider(slider_SprintSpeed->GetValue(), HumanSpeedType::Sprint));
  GetConfiguration()->Set(kPlayerSwitchModeConfigKey, slider_PlayerSwitchMode->GetValue());
  GetConfiguration()->Set("gameplay_quantizeddirectionbias", slider_Quantization->GetValue());

  GetConfiguration()->SaveFile(GetConfigFilename());

  Gui2Page::Exit();
}

// CONTROLLER MENU

ControllerPage::ControllerPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* frame =
      new Gui2Frame(windowManager, "frame_settings_controller", 15, 15, 70, 70, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_controller", 2, 2, 66, 3,
                                       Localization::GetInstance().Translate("controller_title"));
  frame->AddView(title);
  title->Show();

  Gui2Button* buttonKeyboard =
      new Gui2Button(windowManager, "button_keyboard", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("controller_keyboard"));
  Gui2Button* buttonGamepads =
      new Gui2Button(windowManager, "button_gamepads", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("controller_gamepads"));
  Gui2Button* buttonBack =
      new Gui2Button(windowManager, "button_settings_controller_back", 0, 0, 30, 4,
                     Localization::GetInstance().Translate("action_back"));

  buttonKeyboard->sig_OnClick.connect([this](...) { GoKeyboard(); });
  buttonGamepads->sig_OnClick.connect([this](...) { GoGamepads(); });
  buttonBack->sig_OnClick.connect([this](...) { GoBack(); });

  Gui2Grid* grid = new Gui2Grid(windowManager, "controllersettingsgrid", 2, 8, 66, 58);

  grid->AddView(buttonKeyboard, 0, 0);
  grid->AddView(buttonGamepads, 1, 0);
  grid->AddView(buttonBack, 2, 0);

  grid->UpdateLayout(0.5);

  frame->AddView(grid);
  FitSettingsFrameToGrid(frame, grid);
  grid->Show();

  buttonKeyboard->SetFocus();

  this->Show();
}

ControllerPage::~ControllerPage() {}

void ControllerPage::GoKeyboard() {
  CreatePage(e_PageID_Keyboard);
}

void ControllerPage::GoGamepads() {
  CreatePage(e_PageID_Gamepads);
}

// CONTROLLERS: KEYBOARD MENU

KeyboardPage::KeyboardPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* frame = new Gui2Frame(windowManager, "frame_settings_keyboard", 15, 5, 70, 90, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_controller_keyboard", 2, 2,
                                       66, 3, TR("settings_keyboard_title"));
  frame->AddView(title);
  title->Show();

  // Show the bindings the keyboard device resolved (saved physical keys on the
  // current layout), not raw config values.
  HIDKeyboard* keyboardDevice = nullptr;
  if (IHIDevice* device = GetControllerIfAvailable(0)) {
    if (device->GetDeviceType() == e_HIDeviceType_Keyboard)
      keyboardDevice = static_cast<HIDKeyboard*>(device);
  }
  for (int i = 0; i < 18; i++) {
    keyButtons[i] = 0;
    keyIDs[i] = keyboardDevice ? keyboardDevice->GetFunctionMapping((e_ButtonFunction)i)
                               : HIDKeyboard::DefaultKey(i);
  }

  Gui2Button* buttonDefaults =
      new Gui2Button(windowManager, "button_keyboard_defaults", 0, 0, 30, 3,
                     Localization::GetInstance().Translate("settings_reset_defaults"));
  buttonDefaults->sig_OnClick.connect([this](...) { SetDefaults(); });

  Gui2Caption* captionNorth =
      new Gui2Caption(windowManager, "caption_keyboard_north", 0, 0, 44, 3, TR("control_move_up"));
  keyButtons[0] =
      new Gui2Button(windowManager, "button_keyboard_up", 0, 0, 16, 3, KeyDisplayName(keyIDs[0]));
  keyButtons[0]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 0, TR("control_move_up")));

  Gui2Caption* captionEast = new Gui2Caption(windowManager, "caption_keyboard_east", 0, 0, 44, 3,
                                             TR("control_move_right"));
  keyButtons[1] =
      new Gui2Button(windowManager, "button_keyboard_east", 0, 0, 16, 3, KeyDisplayName(keyIDs[1]));
  keyButtons[1]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 1, TR("control_move_right")));

  Gui2Caption* captionSouth = new Gui2Caption(windowManager, "caption_keyboard_south", 0, 0, 44, 3,
                                              TR("control_move_down"));
  keyButtons[2] = new Gui2Button(windowManager, "button_keyboard_south", 0, 0, 16, 3,
                                 KeyDisplayName(keyIDs[2]));
  keyButtons[2]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 2, TR("control_move_down")));

  Gui2Caption* captionWest =
      new Gui2Caption(windowManager, "caption_keyboard_west", 0, 0, 44, 3, TR("control_move_left"));
  keyButtons[3] =
      new Gui2Button(windowManager, "button_keyboard_west", 0, 0, 16, 3, KeyDisplayName(keyIDs[3]));
  keyButtons[3]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 3, TR("control_move_left")));

  Gui2Caption* captionThrough = new Gui2Caption(windowManager, "caption_keyboard_through", 0, 0, 44,
                                                3, TR("control_through_pass_on_ball"));
  keyButtons[4] = new Gui2Button(windowManager, "button_keyboard_through", 0, 0, 16, 3,
                                 KeyDisplayName(keyIDs[4]));
  keyButtons[4]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 4, TR("control_through_pass")));

  Gui2Caption* captionHigh = new Gui2Caption(windowManager, "caption_keyboard_high", 0, 0, 44, 3,
                                             TR("control_high_pass_on_ball"));
  keyButtons[5] =
      new Gui2Button(windowManager, "button_keyboard_high", 0, 0, 16, 3, KeyDisplayName(keyIDs[5]));
  keyButtons[5]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 5, TR("control_high_pass")));

  Gui2Caption* captionPass = new Gui2Caption(windowManager, "caption_keyboard_pass", 0, 0, 44, 3,
                                             TR("control_short_pass_on_ball"));
  keyButtons[6] =
      new Gui2Button(windowManager, "button_keyboard_pass", 0, 0, 16, 3, KeyDisplayName(keyIDs[6]));
  keyButtons[6]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 6, TR("control_short_pass")));

  Gui2Caption* captionShoot = new Gui2Caption(windowManager, "caption_keyboard_shoot", 0, 0, 44, 3,
                                              TR("control_shot_on_ball"));
  keyButtons[7] = new Gui2Button(windowManager, "button_keyboard_shoot", 0, 0, 16, 3,
                                 KeyDisplayName(keyIDs[7]));
  keyButtons[7]->sig_OnClick.connect(std::bind(&KeyboardPage::SetKey, this, 7, TR("control_shot")));

  Gui2Caption* captionKeeper = new Gui2Caption(windowManager, "caption_keyboard_keeper", 0, 0, 44,
                                               3, TR("control_keeper_rush_off_ball"));
  keyButtons[8] = new Gui2Button(windowManager, "button_keyboard_keeper", 0, 0, 16, 3,
                                 KeyDisplayName(keyIDs[8]));
  keyButtons[8]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 8, TR("control_keeper_rush")));

  Gui2Caption* captionSliding = new Gui2Caption(windowManager, "caption_keyboard_sliding", 0, 0, 44,
                                                3, TR("control_sliding_off_ball"));
  keyButtons[9] = new Gui2Button(windowManager, "button_keyboard_sliding", 0, 0, 16, 3,
                                 KeyDisplayName(keyIDs[9]));
  keyButtons[9]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 9, TR("control_sliding")));

  Gui2Caption* captionPressure = new Gui2Caption(windowManager, "caption_keyboard_pressure", 0, 0,
                                                 44, 3, TR("control_pressure_off_ball"));
  keyButtons[10] = new Gui2Button(windowManager, "button_keyboard_pressure", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[10]));
  keyButtons[10]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 10, TR("control_pressure")));

  Gui2Caption* captionTeamPressure =
      new Gui2Caption(windowManager, "caption_keyboard_teampressure", 0, 0, 44, 3,
                      TR("control_team_pressure_off_ball"));
  keyButtons[11] = new Gui2Button(windowManager, "button_keyboard_teampressure", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[11]));
  keyButtons[11]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 11, TR("control_team_pressure")));

  Gui2Caption* captionSwitch =
      new Gui2Caption(windowManager, "caption_keyboard_switch", 0, 0, 44, 3, TR("control_switch"));
  keyButtons[12] = new Gui2Button(windowManager, "button_keyboard_switch", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[12]));
  keyButtons[12]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 12, TR("control_switch")));

  Gui2Caption* captionSpecial = new Gui2Caption(windowManager, "caption_keyboard_special", 0, 0, 44,
                                                3, TR("control_special"));
  keyButtons[13] = new Gui2Button(windowManager, "button_keyboard_special", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[13]));
  keyButtons[13]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 13, TR("control_special")));

  Gui2Caption* captionSprint =
      new Gui2Caption(windowManager, "caption_keyboard_sprint", 0, 0, 44, 3, TR("control_sprint"));
  keyButtons[14] = new Gui2Button(windowManager, "button_keyboard_sprint", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[14]));
  keyButtons[14]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 14, TR("control_sprint")));

  Gui2Caption* captionSlow = new Gui2Caption(windowManager, "caption_keyboard_dribble", 0, 0, 44, 3,
                                             TR("control_dribble"));
  keyButtons[15] = new Gui2Button(windowManager, "button_keyboard_dribble", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[15]));
  keyButtons[15]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 15, TR("control_dribble")));

  Gui2Caption* captionSelect =
      new Gui2Caption(windowManager, "caption_keyboard_select", 0, 0, 44, 3, TR("control_select"));
  keyButtons[16] = new Gui2Button(windowManager, "button_keyboard_select", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[16]));
  keyButtons[16]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 16, TR("control_select")));

  Gui2Caption* captionStart =
      new Gui2Caption(windowManager, "caption_keyboard_start", 0, 0, 44, 3, TR("control_start"));
  keyButtons[17] = new Gui2Button(windowManager, "button_keyboard_start", 0, 0, 16, 3,
                                  KeyDisplayName(keyIDs[17]));
  keyButtons[17]->sig_OnClick.connect(
      std::bind(&KeyboardPage::SetKey, this, 17, TR("control_start")));

  Gui2Grid* grid = new Gui2Grid(windowManager, "grid_keyboard_settings_keys", 0, 0, 60, 50);
  grid->SetWrapping(false);

  grid->AddView(captionNorth, 0, 0);
  grid->AddView(keyButtons[0], 0, 1);
  grid->AddView(captionEast, 1, 0);
  grid->AddView(keyButtons[1], 1, 1);
  grid->AddView(captionSouth, 2, 0);
  grid->AddView(keyButtons[2], 2, 1);
  grid->AddView(captionWest, 3, 0);
  grid->AddView(keyButtons[3], 3, 1);

  grid->AddView(captionThrough, 4, 0);
  grid->AddView(keyButtons[4], 4, 1);
  grid->AddView(captionHigh, 5, 0);
  grid->AddView(keyButtons[5], 5, 1);
  grid->AddView(captionPass, 6, 0);
  grid->AddView(keyButtons[6], 6, 1);
  grid->AddView(captionShoot, 7, 0);
  grid->AddView(keyButtons[7], 7, 1);

  grid->AddView(captionKeeper, 8, 0);
  grid->AddView(keyButtons[8], 8, 1);
  grid->AddView(captionSliding, 9, 0);
  grid->AddView(keyButtons[9], 9, 1);
  grid->AddView(captionPressure, 10, 0);
  grid->AddView(keyButtons[10], 10, 1);
  grid->AddView(captionTeamPressure, 11, 0);
  grid->AddView(keyButtons[11], 11, 1);

  grid->AddView(captionSwitch, 12, 0);
  grid->AddView(keyButtons[12], 12, 1);
  grid->AddView(captionSpecial, 13, 0);
  grid->AddView(keyButtons[13], 13, 1);
  grid->AddView(captionSprint, 14, 0);
  grid->AddView(keyButtons[14], 14, 1);
  grid->AddView(captionSlow, 15, 0);
  grid->AddView(keyButtons[15], 15, 1);

  grid->AddView(captionSelect, 16, 0);
  grid->AddView(keyButtons[16], 16, 1);
  grid->AddView(captionStart, 17, 0);
  grid->AddView(keyButtons[17], 17, 1);

  Gui2Grid* wrapperGrid =
      new Gui2Grid(windowManager, "grid_keyboard_settings_wrapper", 2, 7, 66, 80);
  wrapperGrid->SetWrapping(false);

  wrapperGrid->AddView(buttonDefaults, 0, 0);
  wrapperGrid->AddView(grid, 1, 0);

  Gui2Button* backButton = new Gui2Button(windowManager, "button_settings_keyboard_back", 0, 0, 30,
                                          3, Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });
  wrapperGrid->AddView(backButton, 2, 0);

  grid->SetMaxVisibleRows(12);
  grid->UpdateLayout(0.5);
  wrapperGrid->UpdateLayout(0.0);

  frame->AddView(wrapperGrid);
  FitSettingsFrameToGrid(frame, wrapperGrid);
  wrapperGrid->Show();

  frame->Show();

  keyButtons[0]->SetFocus();

  this->Show();

  sig_OnClose.connect([this](...) { OnClose(); });
}

KeyboardPage::~KeyboardPage() {}

void KeyboardPage::OnClose() {
  IHIDevice* controller = GetControllerIfAvailable(0);
  if (!controller || controller->GetDeviceType() != e_HIDeviceType_Keyboard) {
    return;
  }
  for (int i = 0; i < e_ButtonFunction_Size; i++) {
    static_cast<HIDKeyboard*>(controller)->SetFunctionMapping(i, keyIDs[i]);
  }

  controller->SaveConfig();
}

void KeyboardPage::SetDefaults() {
  for (int i = 0; i < 18; i++) {
    keyIDs[i] = HIDKeyboard::DefaultKey(i);
    keyButtons[i]->GetCaptionWidget()->SetCaption(KeyDisplayName(keyIDs[i]));
  }
}

void KeyboardPage::SetKey(int buttonID, const std::string& name) {
  bg = new Gui2Frame(windowManager, "image_capturekey_bg", 0, 47, 100, 5, true);

  pressKeyCaption = new Gui2Caption(windowManager, "caption_settings_keyboard_presskey", 0, 48, 100,
                                    3, TRF("settings_press_key_for", {name}));
  pressKeyCaption->SetPosition(50 - pressKeyCaption->GetTextWidthPercent() * 0.5, 48);

  bg->SetPosition(50 - pressKeyCaption->GetTextWidthPercent() * 0.5 - 1, 47);
  bg->SetSize(pressKeyCaption->GetTextWidthPercent() + 2, 5);

  captureKey = new Gui2CaptureKey(windowManager, "capturekey_settings_keyboard");
  captureKey->sig_OnKey.connect(std::bind(&KeyboardPage::SetKeyDone, this, buttonID));

  this->AddView(bg);
  this->AddView(pressKeyCaption);
  this->AddView(captureKey);
  bg->Show();
  pressKeyCaption->Show();
  captureKey->Show();
  captureKey->SetFocus();
}

void KeyboardPage::SetKeyDone(int buttonID) {
  SDL_Keycode value = (SDL_Keycode)captureKey->GetKeyID();
  // Keys with fixed meanings (pause, stats overlay, quit) cannot also be
  // match actions; keep the previous binding if one is chosen.
  const bool reserved = value == SDLK_ESCAPE || value == SDLK_TAB || value == SDLK_F12;
  if (!reserved) {
    keyButtons[buttonID]->GetCaptionWidget()->SetCaption(KeyDisplayName(value));
    keyIDs[buttonID] = value;
  }
  keyButtons[buttonID]->SetFocus();

  bg->Exit();
  delete bg;
  pressKeyCaption->Exit();
  delete pressKeyCaption;
  captureKey->Exit();
  delete captureKey;
}

// CONTROLLERS: GAMEPADS MENU

GamepadsPage::GamepadsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  GetMenuTask()->SetActiveJoystickID(0);

  Gui2Frame* frame = new Gui2Frame(windowManager, "frame_settings_gamepads", 15, 15, 70, 70, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_controller_gamepads", 2, 2,
                                       66, 3, TR("controller_gamepads"));
  frame->AddView(title);
  title->Show();

  const std::vector<IHIDevice*>& controllers = GetControllers();

  Gui2Grid* grid = new Gui2Grid(windowManager, "grid_settings_controller_gamepads", 2, 8, 66, 58);

  int x = 0;
  for (unsigned int i = 0; i < controllers.size(); i++) {
    if (controllers.at(i)->GetDeviceType() == e_HIDeviceType_Gamepad) {
      Gui2Button* buttonGamepad =
          new Gui2Button(windowManager, "button_gamepadsmenu_gamepad" + int_to_str(i), 0, 0, 60, 3,
                         controllers.at(i)->GetDisplayName());
      buttonGamepad->sig_OnClick.connect(std::bind(&GamepadsPage::GoGamepadSetup, this, i));
      grid->AddView(buttonGamepad, x, 0);
      if (x == 0)
        buttonGamepad->SetFocus();
      x++;
    }
  }

  grid->UpdateLayout(0.5);
  frame->AddView(grid);
  grid->Show();

  if (x == 0) {
    AddSettingsNotice(this, windowManager, "caption_settings_controller_gamepads_empty", 62,
                      TR("settings_no_gamepads"));
    Gui2Button* backButton = AddSettingsBackButton(this, windowManager, "button_gamepadsmenu_back");
    backButton->SetFocus();
  } else {
    Gui2Button* backButton = new Gui2Button(windowManager, "button_gamepadsmenu_back", 0, 0, 30, 3,
                                            Localization::GetInstance().Translate("action_back"));
    backButton->sig_OnClick.connect([this](...) { GoBack(); });
    grid->AddView(backButton, x, 0);
    grid->UpdateLayout(0.5);
    backButton->Show();  // the grid was already shown, so it does not show late children
    FitSettingsFrameToGrid(frame, grid);
  }

  this->Show();
}

GamepadsPage::~GamepadsPage() {}

void GamepadsPage::GoGamepadSetup(int controllerID) {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }
  GetMenuTask()->SetActiveJoystickID(controller->GetGamepadID());

  Properties properties;
  properties.Set("controllerID", controllerID);
  CreatePage(e_PageID_GamepadSetup, properties);
}

// (SPECIFIC) GAMEPAD SETUP

namespace {

std::string GamepadLayoutCaption(controlpresets::GamepadPreset preset) {
  return TRF("gamepad_layout",
             {TR(preset == controlpresets::GamepadPreset::Fifa ? "gamepad_layout_fifa"
                                                               : "gamepad_layout_pes")});
}

std::string GamepadInvertCaption(bool invert) {
  return TRF("gamepad_invert_vertical", {TR(invert ? "gamepad_option_on" : "gamepad_option_off")});
}

std::string GamepadDeadzoneCaption(float deadzone) {
  return TRF("gamepad_stick_deadzone",
             {std::to_string(static_cast<int>(std::lround(deadzone * 100.0f))) + "%"});
}

std::string GamepadRumbleCaption(float strength) {
  const char* key = strength <= 0.0f  ? "gamepad_rumble_off"
                    : strength < 1.0f ? "gamepad_rumble_half"
                                      : "gamepad_rumble_full";
  return TRF("gamepad_rumble", {TR(key)});
}

}  // namespace

GamepadSetupPage::GamepadSetupPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  int controllerID = pageData.properties->GetInt("controllerID");

  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_controller_gamepadsetup",
                                         20, 20, 60, 3, TR("settings_gamepad_unavailable"));
    this->AddView(title);
    title->Show();

    AddSettingsNotice(this, windowManager, "caption_settings_controller_gamepadsetup_invalid", 45,
                      TR("settings_gamepad_disconnected"));
    Gui2Button* backButton =
        AddSettingsBackButton(this, windowManager, "button_gamepadsetupmenu_back");
    backButton->SetFocus();
    this->Show();
    return;
  }

  Gui2Frame* frame =
      new Gui2Frame(windowManager, "frame_settings_gamepadsetup", 15, 12, 70, 76, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_settings_controller_gamepadsetup", 2, 2, 66, 3,
                      TRF("gamepad_setup_title", {controller->GetDisplayName()}));
  frame->AddView(title);
  title->Show();

  std::string profileText = TRF("gamepad_hardware_profile", {controller->GetControllerTypeName()});
  Gui2Caption* profileCap =
      new Gui2Caption(windowManager, "caption_gamepad_profile", 2, 6, 66, 2.5f, profileText);
  profileCap->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  frame->AddView(profileCap);
  profileCap->Show();

  Gui2Button* buttonCalibration =
      new Gui2Button(windowManager, "button_gamepadsetupmenu_calibration", 0, 0, 36, 3,
                     TR("gamepad_axes_calibration"));
  buttonCalibration->sig_OnClick.connect(
      std::bind(&GamepadSetupPage::GoGamepadCalibrationPage, this, controllerID));
  Gui2Button* buttonMapping = new Gui2Button(windowManager, "button_gamepadsetupmenu_mapping", 0, 0,
                                             36, 3, TR("gamepad_button_mapping"));
  buttonMapping->sig_OnClick.connect(
      std::bind(&GamepadSetupPage::GoGamepadMappingPage, this, controllerID));
  Gui2Button* buttonFunction = new Gui2Button(windowManager, "button_gamepadsetupmenu_function", 0,
                                              0, 36, 3, TR("gamepad_function_setup"));
  buttonFunction->sig_OnClick.connect(
      std::bind(&GamepadSetupPage::GoGamepadFunctionPage, this, controllerID));

  Gui2Button* buttonReset =
      new Gui2Button(windowManager, "button_gamepadsetupmenu_reset", 0, 0, 36, 3,
                     Localization::GetInstance().Translate("settings_reset_defaults"));
  buttonReset->sig_OnClick.connect(
      std::bind(&GamepadSetupPage::ResetToAutoDetectProfile, this, controllerID));

  // Layout preset and per-pad options. Each click cycles the value, saves it,
  // and updates the button's own caption.
  Gui2Button* buttonLayout = new Gui2Button(windowManager, "button_gamepadsetupmenu_layout", 0, 0,
                                            36, 3, GamepadLayoutCaption(controller->GetPreset()));
  buttonLayout->sig_OnClick.connect([controllerID, buttonLayout](...) {
    if (HIDGamepad* pad = GetGamepadIfAvailable(controllerID)) {
      const auto next = pad->GetPreset() == controlpresets::GamepadPreset::Pes
                            ? controlpresets::GamepadPreset::Fifa
                            : controlpresets::GamepadPreset::Pes;
      pad->ApplyPreset(next);
      buttonLayout->GetCaptionWidget()->SetCaption(GamepadLayoutCaption(next));
    }
  });
  Gui2Button* buttonInvert =
      new Gui2Button(windowManager, "button_gamepadsetupmenu_invert", 0, 0, 36, 3,
                     GamepadInvertCaption(controller->GetInvertVertical()));
  buttonInvert->sig_OnClick.connect([controllerID, buttonInvert](...) {
    if (HIDGamepad* pad = GetGamepadIfAvailable(controllerID)) {
      pad->SetInvertVertical(!pad->GetInvertVertical());
      buttonInvert->GetCaptionWidget()->SetCaption(GamepadInvertCaption(pad->GetInvertVertical()));
    }
  });
  Gui2Button* buttonDeadzone =
      new Gui2Button(windowManager, "button_gamepadsetupmenu_deadzone", 0, 0, 36, 3,
                     GamepadDeadzoneCaption(controller->GetStickDeadzone()));
  buttonDeadzone->sig_OnClick.connect([controllerID, buttonDeadzone](...) {
    if (HIDGamepad* pad = GetGamepadIfAvailable(controllerID)) {
      pad->SetStickDeadzone(controlpresets::NextStickDeadzone(pad->GetStickDeadzone()));
      buttonDeadzone->GetCaptionWidget()->SetCaption(
          GamepadDeadzoneCaption(pad->GetStickDeadzone()));
    }
  });
  Gui2Button* buttonRumble =
      new Gui2Button(windowManager, "button_gamepadsetupmenu_rumble", 0, 0, 36, 3,
                     GamepadRumbleCaption(controller->GetRumbleStrength()));
  buttonRumble->sig_OnClick.connect([controllerID, buttonRumble](...) {
    if (HIDGamepad* pad = GetGamepadIfAvailable(controllerID)) {
      pad->SetRumbleStrength(controlpresets::NextRumbleStrength(pad->GetRumbleStrength()));
      buttonRumble->GetCaptionWidget()->SetCaption(GamepadRumbleCaption(pad->GetRumbleStrength()));
      if (pad->GetRumbleStrength() > 0.0f)
        pad->SetRumble(0.6f, 0.6f, 250);  // let the player feel the new strength
    }
  });

  Gui2Grid* grid =
      new Gui2Grid(windowManager, "grid_settings_controller_gamepadsetup", 2, 10, 66, 56);

  grid->AddView(buttonLayout, 0, 0);
  grid->AddView(buttonInvert, 1, 0);
  grid->AddView(buttonDeadzone, 2, 0);
  grid->AddView(buttonRumble, 3, 0);
  grid->AddView(buttonCalibration, 4, 0);
  grid->AddView(buttonMapping, 5, 0);
  grid->AddView(buttonFunction, 6, 0);
  grid->AddView(buttonReset, 7, 0);

  grid->UpdateLayout(0.5);
  frame->AddView(grid);
  grid->Show();

  AddSettingsBackButton(this, windowManager, "button_gamepadsetup_back");
  buttonLayout->SetFocus();

  this->Show();
}

GamepadSetupPage::~GamepadSetupPage() {}

void GamepadSetupPage::GoGamepadCalibrationPage(int controllerID) {
  Properties properties;
  properties.Set("controllerID", controllerID);
  CreatePage(e_PageID_GamepadCalibration, properties);
}

void GamepadSetupPage::GoGamepadMappingPage(int controllerID) {
  Properties properties;
  properties.Set("controllerID", controllerID);
  CreatePage(e_PageID_GamepadMapping, properties);
}

void GamepadSetupPage::GoGamepadFunctionPage(int controllerID) {
  Properties properties;
  properties.Set("controllerID", controllerID);
  CreatePage(e_PageID_GamepadFunction, properties);
}

void GamepadSetupPage::ResetToAutoDetectProfile(int controllerID) {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (controller) {
    controller->ResetToDefaults();
    if (controllerID == 1)
      GetMenuTask()->SetEventJoyButtons(controller->GetControllerMapping(e_ControllerButton_A),
                                        controller->GetControllerMapping(e_ControllerButton_B));
  }
  Properties properties;
  properties.Set("controllerID", controllerID);
  CreatePage(e_PageID_GamepadSetup, properties);
}

// GAMEPAD CALIBRATION

GamepadCalibrationPage::GamepadCalibrationPage(Gui2WindowManager* windowManager,
                                               const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  controllerID = pageData.properties->GetInt("controllerID");

  if (!GetGamepadIfAvailable(controllerID)) {
    Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_calibration_missing", 20,
                                         20, 60, 3, TR("gamepad_calibration_title"));
    this->AddView(title);
    title->Show();
    AddSettingsNotice(this, windowManager, "caption_settings_calibration_invalid", 45,
                      TR("settings_gamepad_disconnected"));
    Gui2Button* backButton =
        AddSettingsBackButton(this, windowManager, "button_settings_calibration_back");
    backButton->SetFocus();
    this->Show();
    return;
  }

  // inverted default values
  for (int i = 0; i < _JOYSTICK_MAXAXES; i++) {
    min[i] = 32768;
    max[i] = -32767;
  }

  bg = new Gui2Frame(windowManager, "image_settings_calibration_bg", 15, 35, 70, 22, true);
  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_calibration_title", 0, 0,
                                       100, 3.5, TR("gamepad_calibration_title"));
  title->SetPosition(50 - title->GetTextWidthPercent() * 0.5, 37);

  captionExplanation[0] = new Gui2Caption(windowManager, "caption_settings_calibration_info1", 0, 0,
                                          100, 3, TR("gamepad_calibration_step1"));
  captionExplanation[1] = new Gui2Caption(windowManager, "caption_settings_calibration_info2", 0, 0,
                                          100, 3, TR("gamepad_calibration_step2"));
  captionExplanation[2] = new Gui2Caption(windowManager, "caption_settings_calibration_info3", 0, 0,
                                          100, 3, TR("gamepad_calibration_step3"));
  for (int i = 0; i < 3; i++) {
    captionExplanation[i]->SetPosition(50 - captionExplanation[i]->GetTextWidthPercent() * 0.5,
                                       43 + i * 4);
  }

  this->AddView(bg);
  this->AddView(title);
  this->AddView(captionExplanation[0]);
  this->AddView(captionExplanation[1]);
  this->AddView(captionExplanation[2]);
  bg->Show();
  title->Show();
  captionExplanation[0]->Show();
  captionExplanation[1]->Show();
  captionExplanation[2]->Show();

  this->SetFocus();
  this->Show();
}

GamepadCalibrationPage::~GamepadCalibrationPage() {}

void GamepadCalibrationPage::Process() {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }

  for (int i = 0; i < _JOYSTICK_MAXAXES; i++) {
    float value = UserEventManager::GetInstance().GetJoystickAxisRaw(controller->GetGamepadID(), i);
    if (value < min[i])
      min[i] = value;
    if (value > max[i])
      max[i] = value;
  }
}

void GamepadCalibrationPage::ProcessWindowingEvent(WindowingEvent* event) {
  if (event->IsActivate()) {
    SaveCalibration();
    GoBack();
    return;
  }
  if (event->IsEscape()) {
    GoBack();
    return;
  }
  Gui2Page::ProcessWindowingEvent(event);
}

void GamepadCalibrationPage::ProcessKeyboardEvent(KeyboardEvent* event) {
  if (event->GetKeyOnce(SDLK_RETURN) || event->GetKeyOnce(SDLK_KP_ENTER) ||
      event->GetKeyOnce(SDLK_SPACE)) {
    SaveCalibration();
    GoBack();
    return;
  }
  if (event->GetKeyOnce(SDLK_ESCAPE) || event->GetKeyOnce(SDLK_BACKSPACE)) {
    GoBack();
    return;
  }
}

void GamepadCalibrationPage::ProcessJoystickEvent(JoystickEvent* event) {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }
  int joyID = controller->GetGamepadID();
  // Check Activate button (A / Start) or Escape button (B / Back)
  if (event->GetButton(joyID, 0) || event->GetButton(joyID, 7)) {  // A or Start
    SaveCalibration();
    GoBack();
    return;
  }
  if (event->GetButton(joyID, 1) || event->GetButton(joyID, 6)) {  // B or Back
    GoBack();
    return;
  }
}

void GamepadCalibrationPage::SaveCalibration() {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }

  for (int i = 0; i < _JOYSTICK_MAXAXES; i++) {
    // An axis that was not moved through most of its travel (forgotten
    // trigger, absent axis) would get a near-zero range and read as dead.
    // Keep its previous calibration instead.
    const float kMinCalibratedRange = 8000.0f;
    if (max[i] - min[i] < kMinCalibratedRange)
      continue;
    float rest = UserEventManager::GetInstance().GetJoystickAxisRaw(controller->GetGamepadID(), i);
    UserEventManager::GetInstance().SetJoystickAxisCalibration(controller->GetGamepadID(), i,
                                                               min[i], max[i], rest);
    GetConfiguration()->Set(
        ("input_gamepad_" + controller->GetIdentifier() + "_calibration_" + int_to_str(i) + "_min")
            .c_str(),
        min[i]);
    GetConfiguration()->Set(
        ("input_gamepad_" + controller->GetIdentifier() + "_calibration_" + int_to_str(i) + "_max")
            .c_str(),
        max[i]);
    GetConfiguration()->Set(
        ("input_gamepad_" + controller->GetIdentifier() + "_calibration_" + int_to_str(i) + "_rest")
            .c_str(),
        rest);
  }

  GetConfiguration()->SaveFile(GetConfigFilename());
}

// GAMEPAD BUTTON MAPPING

GamepadMappingPage::GamepadMappingPage(Gui2WindowManager* windowManager,
                                       const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  controllerID = pageData.properties->GetInt("controllerID");

  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    Gui2Caption* title =
        new Gui2Caption(windowManager, "caption_settings_controller_gamepadmapping", 10, 20, 80, 3,
                        TR("gamepad_button_mapping"));
    this->AddView(title);
    title->Show();
    AddSettingsNotice(this, windowManager, "caption_settings_controller_gamepadmapping_invalid", 45,
                      TR("settings_gamepad_disconnected"));
    Gui2Button* backButton =
        AddSettingsBackButton(this, windowManager, "button_gamepadmapping_back");
    backButton->SetFocus();
    this->Show();
    return;
  }

  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_settings_controller_gamepadmapping", 10, 20, 80, 3,
                      TRF("gamepad_mapping_title", {controller->GetDisplayName()}));
  this->AddView(title);
  title->Show();

  const float controllerDiagramWidth = windowManager->GetWidthPercentForHeight(
      kControllerDiagramHeight, kControllerDiagramAspectRatio);
  Gui2Image* controller_left = new Gui2Image(windowManager, "image_controller_left", 0, 0,
                                             controllerDiagramWidth, kControllerDiagramHeight);
  controller_left->LoadImage("media/menu/controller/controller_left.png");

  Gui2Image* controller_right = new Gui2Image(windowManager, "image_controller_right", 0, 0,
                                              controllerDiagramWidth, kControllerDiagramHeight);
  controller_right->LoadImage("media/menu/controller/controller_right.png");

  std::string gpbuttonIDs_string[e_ControllerButton_Size];
  for (int i = 0; i < e_ControllerButton_Size; i++) {
    gpbuttonButtons[i] = 0;
    gpbuttonIDs[i] = controller->GetControllerMapping((e_ControllerButton)i);
    if (gpbuttonIDs[i] >= 0) {  // button
      gpbuttonIDs_string[i] = int_to_str(gpbuttonIDs[i]);
    } else {  // axis
      // decode axis info
      signed int value = -gpbuttonIDs[i] - 1;
      signed int sign = ((value % 2) * 2) - 1;
      value /= 2;
      std::string signStr;
      (sign == -1) ? signStr = "-" : signStr = "+";
      gpbuttonIDs_string[i] = "A" + int_to_str(value) + signStr;
    }
  }

  Gui2Caption* captionUp =
      new Gui2Caption(windowManager, "caption_gamepad_up", 0, 0, 10, 3, TR("control_dpad_up"));
  gpbuttonButtons[0] =
      new Gui2Button(windowManager, "button_gamepad_up", 0, 0, 8, 3, gpbuttonIDs_string[0]);
  gpbuttonButtons[0]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 0, TR("control_dpad_up")));
  gpbuttonButtons[0]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_up.png"));
  gpbuttonButtons[0]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionRight = new Gui2Caption(windowManager, "caption_gamepad_right", 0, 0, 10, 3,
                                              TR("control_dpad_right"));
  gpbuttonButtons[1] =
      new Gui2Button(windowManager, "button_gamepad_right", 0, 0, 8, 3, gpbuttonIDs_string[1]);
  gpbuttonButtons[1]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 1, TR("control_dpad_right")));
  gpbuttonButtons[1]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_right.png"));
  gpbuttonButtons[1]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionDown =
      new Gui2Caption(windowManager, "caption_gamepad_down", 0, 0, 10, 3, TR("control_dpad_down"));
  gpbuttonButtons[2] =
      new Gui2Button(windowManager, "button_gamepad_down", 0, 0, 8, 3, gpbuttonIDs_string[2]);
  gpbuttonButtons[2]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 2, TR("control_dpad_down")));
  gpbuttonButtons[2]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_down.png"));
  gpbuttonButtons[2]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionLeft =
      new Gui2Caption(windowManager, "caption_gamepad_left", 0, 0, 10, 3, TR("control_dpad_left"));
  gpbuttonButtons[3] =
      new Gui2Button(windowManager, "button_gamepad_left", 0, 0, 8, 3, gpbuttonIDs_string[3]);
  gpbuttonButtons[3]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 3, TR("control_dpad_left")));
  gpbuttonButtons[3]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_left.png"));
  gpbuttonButtons[3]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionY = new Gui2Caption(windowManager, "caption_gamepad_Y", 0, 0, 10, 3, "Y");
  gpbuttonButtons[4] =
      new Gui2Button(windowManager, "button_gamepad_Y", 0, 0, 8, 3, gpbuttonIDs_string[4]);
  gpbuttonButtons[4]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 4, "Y"));
  gpbuttonButtons[4]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_Y.png"));
  gpbuttonButtons[4]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Caption* captionB = new Gui2Caption(windowManager, "caption_gamepad_B", 0, 0, 10, 3, "B");
  gpbuttonButtons[5] =
      new Gui2Button(windowManager, "button_gamepad_B", 0, 0, 8, 3, gpbuttonIDs_string[5]);
  gpbuttonButtons[5]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 5, "B"));
  gpbuttonButtons[5]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_B.png"));
  gpbuttonButtons[5]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Caption* captionA = new Gui2Caption(windowManager, "caption_gamepad_A", 0, 0, 10, 3, "A");
  gpbuttonButtons[6] =
      new Gui2Button(windowManager, "button_gamepad_A", 0, 0, 8, 3, gpbuttonIDs_string[6]);
  gpbuttonButtons[6]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 6, "A"));
  gpbuttonButtons[6]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_A.png"));
  gpbuttonButtons[6]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Caption* captionX = new Gui2Caption(windowManager, "caption_gamepad_X", 0, 0, 10, 3, "X");
  gpbuttonButtons[7] =
      new Gui2Button(windowManager, "button_gamepad_X", 0, 0, 8, 3, gpbuttonIDs_string[7]);
  gpbuttonButtons[7]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 7, "X"));
  gpbuttonButtons[7]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_X.png"));
  gpbuttonButtons[7]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Caption* captionL1 = new Gui2Caption(windowManager, "caption_gamepad_L1", 0, 0, 10, 3, "L1");
  gpbuttonButtons[8] =
      new Gui2Button(windowManager, "button_gamepad_L1", 0, 0, 8, 3, gpbuttonIDs_string[8]);
  gpbuttonButtons[8]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 8, "L1"));
  gpbuttonButtons[8]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_L1.png"));
  gpbuttonButtons[8]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionL2 = new Gui2Caption(windowManager, "caption_gamepad_L2", 0, 0, 10, 3, "L2");
  gpbuttonButtons[9] =
      new Gui2Button(windowManager, "button_gamepad_L2", 0, 0, 8, 3, gpbuttonIDs_string[9]);
  gpbuttonButtons[9]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 9, "L2"));
  gpbuttonButtons[9]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_L2.png"));
  gpbuttonButtons[9]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionR1 = new Gui2Caption(windowManager, "caption_gamepad_R1", 0, 0, 10, 3, "R1");
  gpbuttonButtons[10] =
      new Gui2Button(windowManager, "button_gamepad_R1", 0, 0, 8, 3, gpbuttonIDs_string[10]);
  gpbuttonButtons[10]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 10, "R1"));
  gpbuttonButtons[10]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_R1.png"));
  gpbuttonButtons[10]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Caption* captionR2 = new Gui2Caption(windowManager, "caption_gamepad_R2", 0, 0, 10, 3, "R2");
  gpbuttonButtons[11] =
      new Gui2Button(windowManager, "button_gamepad_R2", 0, 0, 8, 3, gpbuttonIDs_string[11]);
  gpbuttonButtons[11]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 11, "R2"));
  gpbuttonButtons[11]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_R2.png"));
  gpbuttonButtons[11]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Caption* captionSelect =
      new Gui2Caption(windowManager, "caption_gamepad_select", 0, 0, 10, 3, TR("control_select"));
  gpbuttonButtons[12] =
      new Gui2Button(windowManager, "button_gamepad_select", 0, 0, 8, 3, gpbuttonIDs_string[12]);
  gpbuttonButtons[12]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 12, TR("control_select")));
  gpbuttonButtons[12]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left_select.png"));
  gpbuttonButtons[12]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_left, "media/menu/controller/controller_left.png"));

  Gui2Caption* captionStart =
      new Gui2Caption(windowManager, "caption_gamepad_start", 0, 0, 10, 3, TR("control_start"));
  gpbuttonButtons[13] =
      new Gui2Button(windowManager, "button_gamepad_start", 0, 0, 8, 3, gpbuttonIDs_string[13]);
  gpbuttonButtons[13]->sig_OnClick.connect(
      std::bind(&GamepadMappingPage::SetGpbutton, this, 13, TR("control_start")));
  gpbuttonButtons[13]->sig_OnGainFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right_start.png"));
  gpbuttonButtons[13]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));

  Gui2Grid* gridLeft = new Gui2Grid(windowManager, "grid_gamepad_mapping_left", 0, 0, 20, 50);
  gridLeft->SetWrapping(true, false);
  Gui2Grid* gridRight = new Gui2Grid(windowManager, "grid_gamepad_mapping_right", 0, 0, 20, 50);
  gridRight->SetWrapping(true, false);

  gridLeft->AddView(captionL1, 0, 0);
  gridLeft->AddView(gpbuttonButtons[8], 0, 1);
  gridLeft->AddView(captionL2, 1, 0);
  gridLeft->AddView(gpbuttonButtons[9], 1, 1);
  gridLeft->AddView(captionUp, 2, 0);
  gridLeft->AddView(gpbuttonButtons[0], 2, 1);
  gridLeft->AddView(captionRight, 3, 0);
  gridLeft->AddView(gpbuttonButtons[1], 3, 1);
  gridLeft->AddView(captionDown, 4, 0);
  gridLeft->AddView(gpbuttonButtons[2], 4, 1);
  gridLeft->AddView(captionLeft, 5, 0);
  gridLeft->AddView(gpbuttonButtons[3], 5, 1);
  gridLeft->AddView(captionSelect, 6, 0);
  gridLeft->AddView(gpbuttonButtons[12], 6, 1);

  gridRight->AddView(captionR1, 0, 0);
  gridRight->AddView(gpbuttonButtons[10], 0, 1);
  gridRight->AddView(captionR2, 1, 0);
  gridRight->AddView(gpbuttonButtons[11], 1, 1);
  gridRight->AddView(captionY, 2, 0);
  gridRight->AddView(gpbuttonButtons[4], 2, 1);
  gridRight->AddView(captionB, 3, 0);
  gridRight->AddView(gpbuttonButtons[5], 3, 1);
  gridRight->AddView(captionA, 4, 0);
  gridRight->AddView(gpbuttonButtons[6], 4, 1);
  gridRight->AddView(captionX, 5, 0);
  gridRight->AddView(gpbuttonButtons[7], 5, 1);
  gridRight->AddView(captionStart, 6, 0);
  gridRight->AddView(gpbuttonButtons[13], 6, 1);

  Gui2Grid* wrapperGrid =
      new Gui2Grid(windowManager, "grid_gamepad_mappings_wrapper", 10, 25, 80, 50);
  wrapperGrid->SetWrapping(false, true);

  wrapperGrid->AddView(gridLeft, 0, 0);
  wrapperGrid->AddView(controller_left, 0, 1);
  wrapperGrid->AddView(controller_right, 0, 2);
  wrapperGrid->AddView(gridRight, 0, 3);

  gridLeft->UpdateLayout(0.5);
  gridRight->UpdateLayout(0.5);

  wrapperGrid->UpdateLayout(0.0);

  this->AddView(wrapperGrid);
  wrapperGrid->Show();

  AddSettingsBackButton(this, windowManager, "button_gamepadmapping_back");
  gpbuttonButtons[8]->SetFocus();

  this->Show();

  sig_OnClose.connect([this](...) { OnClose(); });
}

GamepadMappingPage::~GamepadMappingPage() {}

void GamepadMappingPage::OnClose() {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }

  for (int i = 0; i < e_ControllerButton_Size; i++) {
    controller->SetControllerMapping((e_ControllerButton)i, gpbuttonIDs[i]);
  }

  if (controllerID == 1)
    GetMenuTask()->SetEventJoyButtons(controller->GetControllerMapping(e_ControllerButton_A),
                                      controller->GetControllerMapping(e_ControllerButton_B));

  controller->SaveConfig();
}

void GamepadMappingPage::SetGpbutton(int buttonID, const std::string& name) {
  controllerID = pageData.properties->GetInt("controllerID");

  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }

  bg = new Gui2Frame(windowManager, "image_capturebutton_bg", 0, 47, 100, 5, true);

  pressGpbuttonCaption = new Gui2Caption(windowManager, "caption_settings_gamepad_pressbutton", 0,
                                         48, 100, 3, TRF("settings_press_button_for", {name}));
  pressGpbuttonCaption->SetPosition(50 - pressGpbuttonCaption->GetTextWidthPercent() * 0.5, 48);

  bg->SetPosition(50 - pressGpbuttonCaption->GetTextWidthPercent() * 0.5 - 1, 47);
  bg->SetSize(pressGpbuttonCaption->GetTextWidthPercent() + 2, 5);

  int gamepadID = controller->GetGamepadID();

  captureGpbutton = new Gui2CaptureJoy(windowManager, "capturekey_settings_gamepad", gamepadID);
  captureGpbutton->sig_OnJoy.connect(
      std::bind(&GamepadMappingPage::SetGpbuttonDone, this, buttonID));

  this->AddView(bg);
  this->AddView(pressGpbuttonCaption);
  this->AddView(captureGpbutton);
  bg->Show();
  pressGpbuttonCaption->Show();
  captureGpbutton->Show();
  captureGpbutton->SetFocus();
}

void GamepadMappingPage::SetGpbuttonDone(int buttonID) {
  // printf("clickah! %i\n", value);
  if (captureGpbutton->GetInputType() == e_JoystickInputType_Button) {
    int value = captureGpbutton->GetButtonID();
    if (value == -1) {
      // ESC cancels the capture (Gui2CaptureJoy emits sig_OnJoy on ESC without
      // setting a button). Leave the mapping untouched and just close the
      // overlay rather than corrupting the assignment to button 0.
      goto cleanup;
    }
    gpbuttonButtons[buttonID]->GetCaptionWidget()->SetCaption(int_to_str(value));
    gpbuttonIDs[buttonID] = value;
  } else if (captureGpbutton->GetInputType() == e_JoystickInputType_Axis) {
    std::string signStr;
    (captureGpbutton->GetAxisSign() == -1) ? signStr = "-" : signStr = "+";
    gpbuttonButtons[buttonID]->GetCaptionWidget()->SetCaption(
        "A" + int_to_str(captureGpbutton->GetAxisID()) + signStr);
    // encode axis in negative values
    signed int value = captureGpbutton->GetAxisID() * -2 - 1;
    if (captureGpbutton->GetAxisSign() == 1)
      value -= 1;
    gpbuttonIDs[buttonID] = value;
  }

cleanup:
  gpbuttonButtons[buttonID]->SetFocus();

  bg->Exit();
  delete bg;
  pressGpbuttonCaption->Exit();
  delete pressGpbuttonCaption;
  captureGpbutton->Exit();
  delete captureGpbutton;
}

// GAMEPAD BUTTON FUNCTION

GamepadFunctionPage::GamepadFunctionPage(Gui2WindowManager* windowManager,
                                         const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  controllerID = pageData.properties->GetInt("controllerID");

  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    Gui2Caption* title =
        new Gui2Caption(windowManager, "caption_settings_controller_gamepadfunction", 10, 10, 80, 3,
                        TR("gamepad_function_setup"));
    this->AddView(title);
    title->Show();
    AddSettingsNotice(this, windowManager, "caption_settings_controller_gamepadfunction_invalid",
                      45, TR("settings_gamepad_disconnected"));
    Gui2Button* backButton =
        AddSettingsBackButton(this, windowManager, "button_gamepadfunction_back");
    backButton->SetFocus();
    this->Show();
    return;
  }

  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_settings_controller_gamepadfunction", 10, 10, 80, 3,
                      TRF("gamepad_function_title", {controller->GetDisplayName()}));
  this->AddView(title);
  title->Show();

  const float controllerDiagramWidth = windowManager->GetWidthPercentForHeight(
      kControllerDiagramHeight, kControllerDiagramAspectRatio);
  Gui2Image* controller_left =
      new Gui2Image(windowManager, "image_controller_left", 60.0f - controllerDiagramWidth * 0.5f,
                    15, controllerDiagramWidth, kControllerDiagramHeight);
  this->AddView(controller_left);
  controller_left->LoadImage("media/menu/controller/controller_left.png");
  controller_left->Show();

  Gui2Image* controller_right =
      new Gui2Image(windowManager, "image_controller_right", 80.0f - controllerDiagramWidth * 0.5f,
                    15, controllerDiagramWidth, kControllerDiagramHeight);
  this->AddView(controller_right);
  controller_right->LoadImage("media/menu/controller/controller_right.png");
  controller_right->Show();

  // modifiers

  std::string modifierStr[4];
  Gui2Image* modifierTargetImage[4];
  std::string modifierTargetImageLRstr[4];
  modifierIDs[0] = controller->GetFunctionMapping(e_ButtonFunction_Switch);
  modifierIDs[1] = controller->GetFunctionMapping(e_ButtonFunction_Special);
  modifierIDs[2] = controller->GetFunctionMapping(e_ButtonFunction_Sprint);
  modifierIDs[3] = controller->GetFunctionMapping(e_ButtonFunction_Dribble);
  for (int i = 0; i < 4; i++) {
    if (modifierIDs[i] == e_ControllerButton_L1) {
      modifierStr[i] = "L1";
      modifierTargetImage[i] = controller_left;
      modifierTargetImageLRstr[i] = "left";
    } else if (modifierIDs[i] == e_ControllerButton_L2) {
      modifierStr[i] = "L2";
      modifierTargetImage[i] = controller_left;
      modifierTargetImageLRstr[i] = "left";
    } else if (modifierIDs[i] == e_ControllerButton_R1) {
      modifierStr[i] = "R1";
      modifierTargetImage[i] = controller_right;
      modifierTargetImageLRstr[i] = "right";
    } else if (modifierIDs[i] == e_ControllerButton_R2) {
      modifierStr[i] = "R2";
      modifierTargetImage[i] = controller_right;
      modifierTargetImageLRstr[i] = "right";
    }
  }

  Gui2Grid* gridModifier =
      new Gui2Grid(windowManager, "grid_gamepad_function_modifier", 0, 0, 20, 20);
  gridModifier->SetWrapping(false, false);

  Gui2Caption* captionModifier = new Gui2Caption(windowManager, "caption_gamepadfunction_modifiers",
                                                 0, 0, 30, 3, TR("gamepad_modifiers"));

  Gui2Caption* captionSwitch = new Gui2Caption(windowManager, "caption_gamepadfunction_switch", 0,
                                               0, 22, 3, TR("control_switch"));
  modifierButtons[0] =
      new Gui2Button(windowManager, "button_gamepadfunction_modifier0", 0, 0, 8, 3, modifierStr[0]);
  modifierButtons[0]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                    modifierButtons[0], gridModifier, modifierIDs));
  modifierButtons[0]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[0],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[0] + "_" +
                    modifierStr[0] + ".png"));
  modifierButtons[0]->sig_OnLoseFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[0],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[0] + ".png"));
  modifierButtons[0]->SetToggleable(true);

  Gui2Caption* captionSpecial = new Gui2Caption(windowManager, "caption_gamepadfunction_special", 0,
                                                0, 22, 3, TR("control_special"));
  modifierButtons[1] =
      new Gui2Button(windowManager, "button_gamepadfunction_modifier1", 0, 0, 8, 3, modifierStr[1]);
  modifierButtons[1]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                    modifierButtons[1], gridModifier, modifierIDs));
  modifierButtons[1]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[1],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[1] + "_" +
                    modifierStr[1] + ".png"));
  modifierButtons[1]->sig_OnLoseFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[1],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[1] + ".png"));
  modifierButtons[1]->SetToggleable(true);

  Gui2Caption* captionSprint = new Gui2Caption(windowManager, "caption_gamepadfunction_sprint", 0,
                                               0, 22, 3, TR("control_sprint"));
  modifierButtons[2] =
      new Gui2Button(windowManager, "button_gamepadfunction_modifier2", 0, 0, 8, 3, modifierStr[2]);
  modifierButtons[2]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                    modifierButtons[2], gridModifier, modifierIDs));
  modifierButtons[2]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[2],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[2] + "_" +
                    modifierStr[2] + ".png"));
  modifierButtons[2]->sig_OnLoseFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[2],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[2] + ".png"));
  modifierButtons[2]->SetToggleable(true);

  Gui2Caption* captionDribble = new Gui2Caption(windowManager, "caption_gamepadfunction_dribble", 0,
                                                0, 22, 3, TR("control_dribble_short"));
  modifierButtons[3] =
      new Gui2Button(windowManager, "button_gamepadfunction_modifier3", 0, 0, 8, 3, modifierStr[3]);
  modifierButtons[3]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                    modifierButtons[3], gridModifier, modifierIDs));
  modifierButtons[3]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[3],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[3] + "_" +
                    modifierStr[3] + ".png"));
  modifierButtons[3]->sig_OnLoseFocus.connect(
      std::bind(&Gui2Image::LoadImage, modifierTargetImage[3],
                "media/menu/controller/controller_" + modifierTargetImageLRstr[3] + ".png"));
  modifierButtons[3]->SetToggleable(true);

  // on the ball

  std::string onTheBallStr[4];
  onTheBallIDs[0] = controller->GetFunctionMapping(e_ButtonFunction_LongPass);
  onTheBallIDs[1] = controller->GetFunctionMapping(e_ButtonFunction_HighPass);
  onTheBallIDs[2] = controller->GetFunctionMapping(e_ButtonFunction_ShortPass);
  onTheBallIDs[3] = controller->GetFunctionMapping(e_ButtonFunction_Shot);
  for (int i = 0; i < 4; i++) {
    if (onTheBallIDs[i] == e_ControllerButton_Y)
      onTheBallStr[i] = "Y";
    else if (onTheBallIDs[i] == e_ControllerButton_B)
      onTheBallStr[i] = "B";
    else if (onTheBallIDs[i] == e_ControllerButton_A)
      onTheBallStr[i] = "A";
    else if (onTheBallIDs[i] == e_ControllerButton_X)
      onTheBallStr[i] = "X";
  }

  Gui2Grid* gridOnTheBall =
      new Gui2Grid(windowManager, "grid_gamepad_function_ontheball", 0, 0, 20, 20);
  gridOnTheBall->SetWrapping(false, false);

  Gui2Caption* captionOnTheBall =
      new Gui2Caption(windowManager, "caption_gamepadfunction_ontheball", 0, 0, 30, 3,
                      TR("gamepad_on_ball_controls"));

  Gui2Caption* captionLongPass = new Gui2Caption(windowManager, "caption_gamepadfunction_longpass",
                                                 0, 0, 22, 3, TR("control_through_pass"));
  onTheBallButtons[0] = new Gui2Button(windowManager, "button_gamepadfunction_ontheball0", 0, 0, 8,
                                       3, onTheBallStr[0]);
  onTheBallButtons[0]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                     onTheBallButtons[0], gridOnTheBall,
                                                     onTheBallIDs));
  onTheBallButtons[0]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + onTheBallStr[0] + ".png"));
  onTheBallButtons[0]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  onTheBallButtons[0]->SetToggleable(true);

  Gui2Caption* captionHighPass = new Gui2Caption(windowManager, "caption_gamepadfunction_highpass",
                                                 0, 0, 22, 3, TR("control_high_pass"));
  onTheBallButtons[1] = new Gui2Button(windowManager, "button_gamepadfunction_ontheball1", 0, 0, 8,
                                       3, onTheBallStr[1]);
  onTheBallButtons[1]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                     onTheBallButtons[1], gridOnTheBall,
                                                     onTheBallIDs));
  onTheBallButtons[1]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + onTheBallStr[1] + ".png"));
  onTheBallButtons[1]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  onTheBallButtons[1]->SetToggleable(true);

  Gui2Caption* captionPass = new Gui2Caption(windowManager, "caption_gamepadfunction_pass", 0, 0,
                                             22, 3, TR("control_short_pass"));
  onTheBallButtons[2] = new Gui2Button(windowManager, "button_gamepadfunction_ontheball2", 0, 0, 8,
                                       3, onTheBallStr[2]);
  onTheBallButtons[2]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                     onTheBallButtons[2], gridOnTheBall,
                                                     onTheBallIDs));
  onTheBallButtons[2]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + onTheBallStr[2] + ".png"));
  onTheBallButtons[2]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  onTheBallButtons[2]->SetToggleable(true);

  Gui2Caption* captionShot = new Gui2Caption(windowManager, "caption_gamepadfunction_shot", 0, 0,
                                             22, 3, TR("control_shot"));
  onTheBallButtons[3] = new Gui2Button(windowManager, "button_gamepadfunction_ontheball3", 0, 0, 8,
                                       3, onTheBallStr[3]);
  onTheBallButtons[3]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                     onTheBallButtons[3], gridOnTheBall,
                                                     onTheBallIDs));
  onTheBallButtons[3]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + onTheBallStr[3] + ".png"));
  onTheBallButtons[3]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  onTheBallButtons[3]->SetToggleable(true);

  // off the ball

  std::string offTheBallStr[4];
  offTheBallIDs[0] = controller->GetFunctionMapping(e_ButtonFunction_KeeperRush);
  offTheBallIDs[1] = controller->GetFunctionMapping(e_ButtonFunction_Sliding);
  offTheBallIDs[2] = controller->GetFunctionMapping(e_ButtonFunction_Pressure);
  offTheBallIDs[3] = controller->GetFunctionMapping(e_ButtonFunction_TeamPressure);
  for (int i = 0; i < 4; i++) {
    if (offTheBallIDs[i] == e_ControllerButton_Y)
      offTheBallStr[i] = "Y";
    else if (offTheBallIDs[i] == e_ControllerButton_B)
      offTheBallStr[i] = "B";
    else if (offTheBallIDs[i] == e_ControllerButton_A)
      offTheBallStr[i] = "A";
    else if (offTheBallIDs[i] == e_ControllerButton_X)
      offTheBallStr[i] = "X";
  }

  Gui2Grid* gridOffTheBall =
      new Gui2Grid(windowManager, "grid_gamepad_function_offtheball", 0, 0, 20, 20);
  gridOffTheBall->SetWrapping(false, false);

  Gui2Caption* captionOffTheBall =
      new Gui2Caption(windowManager, "caption_gamepadfunction_offtheball", 0, 0, 30, 3,
                      TR("gamepad_off_ball_controls"));

  Gui2Caption* captionKeeper = new Gui2Caption(windowManager, "caption_gamepadfunction_keeper", 0,
                                               0, 22, 3, TR("control_keeper_rush"));
  offTheBallButtons[0] = new Gui2Button(windowManager, "button_gamepadfunction_offtheball0", 0, 0,
                                        8, 3, offTheBallStr[0]);
  offTheBallButtons[0]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                      offTheBallButtons[0], gridOffTheBall,
                                                      offTheBallIDs));
  offTheBallButtons[0]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + offTheBallStr[0] + ".png"));
  offTheBallButtons[0]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  offTheBallButtons[0]->SetToggleable(true);

  Gui2Caption* captionSliding = new Gui2Caption(windowManager, "caption_gamepadfunction_sliding", 0,
                                                0, 22, 3, TR("control_sliding"));
  offTheBallButtons[1] = new Gui2Button(windowManager, "button_gamepadfunction_offtheball1", 0, 0,
                                        8, 3, offTheBallStr[1]);
  offTheBallButtons[1]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                      offTheBallButtons[1], gridOffTheBall,
                                                      offTheBallIDs));
  offTheBallButtons[1]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + offTheBallStr[1] + ".png"));
  offTheBallButtons[1]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  offTheBallButtons[1]->SetToggleable(true);

  Gui2Caption* captionPressure = new Gui2Caption(windowManager, "caption_gamepadfunction_pressure",
                                                 0, 0, 22, 3, TR("control_pressure"));
  offTheBallButtons[2] = new Gui2Button(windowManager, "button_gamepadfunction_offtheball2", 0, 0,
                                        8, 3, offTheBallStr[2]);
  offTheBallButtons[2]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                      offTheBallButtons[2], gridOffTheBall,
                                                      offTheBallIDs));
  offTheBallButtons[2]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + offTheBallStr[2] + ".png"));
  offTheBallButtons[2]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  offTheBallButtons[2]->SetToggleable(true);

  Gui2Caption* captionTeamPressure =
      new Gui2Caption(windowManager, "caption_gamepadfunction_teampressure", 0, 0, 22, 3,
                      TR("control_team_pressure"));
  offTheBallButtons[3] = new Gui2Button(windowManager, "button_gamepadfunction_offtheball3", 0, 0,
                                        8, 3, offTheBallStr[3]);
  offTheBallButtons[3]->sig_OnClick.connect(std::bind(&GamepadFunctionPage::SelectGpbutton, this,
                                                      offTheBallButtons[3], gridOffTheBall,
                                                      offTheBallIDs));
  offTheBallButtons[3]->sig_OnGainFocus.connect(
      std::bind(&Gui2Image::LoadImage, controller_right,
                "media/menu/controller/controller_right_" + offTheBallStr[3] + ".png"));
  offTheBallButtons[3]->sig_OnLoseFocus.connect(std::bind(
      &Gui2Image::LoadImage, controller_right, "media/menu/controller/controller_right.png"));
  offTheBallButtons[3]->SetToggleable(true);

  gridModifier->AddView(captionSwitch, 0, 0);
  gridModifier->AddView(modifierButtons[0], 0, 1);
  gridModifier->AddView(captionSpecial, 1, 0);
  gridModifier->AddView(modifierButtons[1], 1, 1);
  gridModifier->AddView(captionSprint, 2, 0);
  gridModifier->AddView(modifierButtons[2], 2, 1);
  gridModifier->AddView(captionDribble, 3, 0);
  gridModifier->AddView(modifierButtons[3], 3, 1);

  gridOnTheBall->AddView(captionLongPass, 0, 0);
  gridOnTheBall->AddView(onTheBallButtons[0], 0, 1);
  gridOnTheBall->AddView(captionHighPass, 1, 0);
  gridOnTheBall->AddView(onTheBallButtons[1], 1, 1);
  gridOnTheBall->AddView(captionPass, 2, 0);
  gridOnTheBall->AddView(onTheBallButtons[2], 2, 1);
  gridOnTheBall->AddView(captionShot, 3, 0);
  gridOnTheBall->AddView(onTheBallButtons[3], 3, 1);

  gridOffTheBall->AddView(captionKeeper, 0, 0);
  gridOffTheBall->AddView(offTheBallButtons[0], 0, 1);
  gridOffTheBall->AddView(captionSliding, 1, 0);
  gridOffTheBall->AddView(offTheBallButtons[1], 1, 1);
  gridOffTheBall->AddView(captionPressure, 2, 0);
  gridOffTheBall->AddView(offTheBallButtons[2], 2, 1);
  gridOffTheBall->AddView(captionTeamPressure, 3, 0);
  gridOffTheBall->AddView(offTheBallButtons[3], 3, 1);

  Gui2Button* buttonDefaults =
      new Gui2Button(windowManager, "button_gamepadfunction_defaults", 0, 0, 30, 3,
                     Localization::GetInstance().Translate("settings_reset_defaults"));
  buttonDefaults->sig_OnClick.connect([this](...) {
    SetDefaults();
    GoBack();
  });

  Gui2Image* spacer = new Gui2Image(windowManager, "tmpspacer", 0, 0, 1, 5);  // todo: spacer widget

  Gui2Grid* wrapperGrid =
      new Gui2Grid(windowManager, "grid_gamepad_function_wrapper", 10, 15, 40, 75);
  wrapperGrid->SetWrapping(false, false);

  wrapperGrid->AddView(buttonDefaults, 0, 0);
  wrapperGrid->AddView(spacer, 1, 0);
  wrapperGrid->AddView(captionModifier, 2, 0);
  wrapperGrid->AddView(gridModifier, 3, 0);
  wrapperGrid->AddView(captionOnTheBall, 4, 0);
  wrapperGrid->AddView(gridOnTheBall, 5, 0);
  wrapperGrid->AddView(captionOffTheBall, 6, 0);
  wrapperGrid->AddView(gridOffTheBall, 7, 0);

  gridModifier->UpdateLayout(0.5);
  gridOnTheBall->UpdateLayout(0.5);
  gridOffTheBall->UpdateLayout(0.5);

  wrapperGrid->UpdateLayout(0.0);

  this->AddView(wrapperGrid);
  wrapperGrid->Show();

  AddSettingsBackButton(this, windowManager, "button_gamepadfunction_back", 92.0f);
  modifierButtons[0]->SetFocus();

  this->Show();

  sig_OnClose.connect([this](...) { OnClose(); });
}

GamepadFunctionPage::~GamepadFunctionPage() {}

void GamepadFunctionPage::OnClose() {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }

  controller->SetFunctionMapping(e_ButtonFunction_Switch, modifierIDs[0]);
  controller->SetFunctionMapping(e_ButtonFunction_Special, modifierIDs[1]);
  controller->SetFunctionMapping(e_ButtonFunction_Sprint, modifierIDs[2]);
  controller->SetFunctionMapping(e_ButtonFunction_Dribble, modifierIDs[3]);

  controller->SetFunctionMapping(e_ButtonFunction_LongPass, onTheBallIDs[0]);
  controller->SetFunctionMapping(e_ButtonFunction_HighPass, onTheBallIDs[1]);
  controller->SetFunctionMapping(e_ButtonFunction_ShortPass, onTheBallIDs[2]);
  controller->SetFunctionMapping(e_ButtonFunction_Shot, onTheBallIDs[3]);

  controller->SetFunctionMapping(e_ButtonFunction_KeeperRush, offTheBallIDs[0]);
  controller->SetFunctionMapping(e_ButtonFunction_Sliding, offTheBallIDs[1]);
  controller->SetFunctionMapping(e_ButtonFunction_Pressure, offTheBallIDs[2]);
  controller->SetFunctionMapping(e_ButtonFunction_TeamPressure, offTheBallIDs[3]);

  controller->SaveConfig();
}

Gui2Button* GetToggledButton(Gui2Grid* grid, Gui2Button* except) {
  std::vector<Gui2View*> allButtons = grid->GetChildren();
  for (int i = 0; i < (signed int)allButtons.size(); i++) {
    if (allButtons.at(i)->GetName().substr(0, 6).compare("button") == 0)
      if (static_cast<Gui2Button*>(allButtons.at(i)) != except)
        if (static_cast<Gui2Button*>(allButtons.at(i))->IsToggled())
          return static_cast<Gui2Button*>(allButtons.at(i));
  }
  return 0;
}

void GamepadFunctionPage::SelectGpbutton(Gui2Button* button, Gui2Grid* grid,
                                         e_ControllerButton controllerButtonIDs[]) {
  Gui2Button* selected = GetToggledButton(grid, button);
  if (selected) {
    // switch buttons
    selected->SetToggled(false);
    button->SetToggled(false);

    int rowSelected = grid->GetRow(selected);
    int rowButton = grid->GetRow(button);
    assert(rowSelected != -1 && rowButton != -1);
    grid->RemoveView(rowSelected, 1);
    grid->RemoveView(rowButton, 1);
    grid->AddView(button, rowSelected, 1);
    button->Show();
    grid->AddView(selected, rowButton, 1);
    selected->Show();
    grid->UpdateLayout(0.5);
    selected->SetFocus();

    int id1 = atoi(
        selected->GetName().substr(selected->GetName().length() - 1, std::string::npos).c_str());
    int id2 =
        atoi(button->GetName().substr(button->GetName().length() - 1, std::string::npos).c_str());

    // swap
    e_ControllerButton tmp = controllerButtonIDs[id1];
    controllerButtonIDs[id1] = controllerButtonIDs[id2];
    controllerButtonIDs[id2] = tmp;
  }
}

void GamepadFunctionPage::SetDefaults() {
  HIDGamepad* controller = GetGamepadIfAvailable(controllerID);
  if (!controller) {
    return;
  }

  modifierIDs[0] = e_ControllerButton_L1;
  modifierIDs[1] = e_ControllerButton_L2;
  modifierIDs[2] = e_ControllerButton_R1;
  modifierIDs[3] = e_ControllerButton_R2;

  onTheBallIDs[0] = e_ControllerButton_Y;
  onTheBallIDs[1] = e_ControllerButton_B;
  onTheBallIDs[2] = e_ControllerButton_A;
  onTheBallIDs[3] = e_ControllerButton_X;

  offTheBallIDs[0] = e_ControllerButton_Y;
  offTheBallIDs[1] = e_ControllerButton_B;
  offTheBallIDs[2] = e_ControllerButton_A;
  offTheBallIDs[3] = e_ControllerButton_X;

  controller->SetFunctionMapping(e_ButtonFunction_Switch, e_ControllerButton_L1);
  controller->SetFunctionMapping(e_ButtonFunction_Special, e_ControllerButton_L2);
  controller->SetFunctionMapping(e_ButtonFunction_Sprint, e_ControllerButton_R1);
  controller->SetFunctionMapping(e_ButtonFunction_Dribble, e_ControllerButton_R2);

  controller->SetFunctionMapping(e_ButtonFunction_LongPass, e_ControllerButton_Y);
  controller->SetFunctionMapping(e_ButtonFunction_HighPass, e_ControllerButton_B);
  controller->SetFunctionMapping(e_ButtonFunction_ShortPass, e_ControllerButton_A);
  controller->SetFunctionMapping(e_ButtonFunction_Shot, e_ControllerButton_X);

  controller->SetFunctionMapping(e_ButtonFunction_KeeperRush, e_ControllerButton_Y);
  controller->SetFunctionMapping(e_ButtonFunction_Sliding, e_ControllerButton_B);
  controller->SetFunctionMapping(e_ButtonFunction_Pressure, e_ControllerButton_A);
  controller->SetFunctionMapping(e_ButtonFunction_TeamPressure, e_ControllerButton_X);
}

// GRAPHICS MENU

bool CheckDuplicate(const std::vector<Resolution>& res, int x, int y) {
  for (unsigned int i = 0; i < res.size(); i++) {
    if (res.at(i).x == x && res.at(i).y == y)
      return true;
  }
  return false;
}

bool Is16By9Resolution(int x, int y) {
  if (x <= 0 || y <= 0) {
    return false;
  }

  int difference = x * 9 - y * 16;
  if (difference < 0) {
    difference = -difference;
  }
  return difference * 100 <= y * 9;
}

GraphicsPage::GraphicsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  Gui2Frame* frame = new Gui2Frame(windowManager, "frame_settings_graphics", 15, 5, 70, 90, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_graphics", 2, 2, 66, 3,
                                       Localization::GetInstance().Translate("graphics_title"));
  frame->AddView(title);
  title->Show();

  Gui2Caption* hint = new Gui2Caption(windowManager, "caption_settings_graphics_hint", 2, 6, 66, 3,
                                      TR("graphics_choose_resolution"));
  frame->AddView(hint);
  hint->Show();

#ifdef WIN32
  DEVMODE dm;  // = { 0 };
  ZeroMemory(&dm, sizeof(dm));
  dm.dmSize = sizeof(dm);
  for (int iModeNum = 0; EnumDisplaySettings(nullptr, iModeNum, &dm) != 0; iModeNum++) {
    Resolution res;
    res.x = dm.dmPelsWidth;
    res.y = dm.dmPelsHeight;
    res.bpp = dm.dmBitsPerPel;
    res.fullscreen = false;
    // cout << "Mode #" << iModeNum << " = " << dm.dmPelsWidth << "x" << dm.dmPelsHeight << endl;
    if (res.bpp == 32 && Is16By9Resolution(res.x, res.y) &&
        !CheckDuplicate(resolutions, res.x, res.y))
      resolutions.push_back(res);
  }
#else
  int display = 0;
  int modes = SDL_GetNumDisplayModes(display);
  for (int i = 0; i < modes; ++i) {
    SDL_DisplayMode mode = {SDL_PIXELFORMAT_UNKNOWN, 0, 0, 0, 0};
    SDL_GetDisplayMode(display, i, &mode);
    Resolution res;
    res.x = mode.w;
    res.y = mode.h;
    res.bpp = SDL_BITSPERPIXEL(mode.format);
    res.fullscreen = false;
    if (Is16By9Resolution(res.x, res.y) && !CheckDuplicate(resolutions, res.x, res.y))
      resolutions.push_back(res);
  }
#endif

  if (resolutions.empty()) {
    Resolution fallback;
    fallback.x = GetConfiguration()->GetInt("context_x", 1280);
    fallback.y = GetConfiguration()->GetInt("context_y", 720);
    if (!Is16By9Resolution(fallback.x, fallback.y)) {
      fallback.x = 1280;
      fallback.y = 720;
    }
    fallback.bpp = 32;
    fallback.fullscreen = false;
    resolutions.push_back(fallback);
  }

  // add fullscreen res'es
  unsigned int resolutionsSize = resolutions.size();
  for (unsigned int i = 0; i < resolutionsSize; i++) {
    Resolution res = resolutions.at(i);
    res.fullscreen = true;
    resolutions.push_back(res);
  }

  Gui2Grid* grid = new Gui2Grid(windowManager, "grid_settings_graphics_reslist", 2, 10, 66, 75);

  int context_width, context_height, context_bpp;
  GetScene2D()->GetContextSize(context_width, context_height, context_bpp);

  int row = 0;
  int col = 0;

  bool fullscreen =
      (GetConfiguration()->Get("context_fullscreen", "false").compare("true") == 0) ? true : false;

  for (unsigned int i = 0; i < resolutions.size(); i++) {
    std::string fullscreenString = "";
    std::string nameSuffix = "";
    if (resolutions.at(i).fullscreen) {
      fullscreenString = " (" + Localization::GetInstance().Translate("graphics_fullscreen") + ")";
      nameSuffix = "_fs";
    }
    Gui2Button* button = new Gui2Button(
        windowManager,
        "button_graphics_res" + int_to_str(resolutions.at(i).x) + "x" +
            int_to_str(resolutions.at(i).y) + nameSuffix,
        0, 0, 30, 3,
        int_to_str(resolutions.at(i).x) + " x " + int_to_str(resolutions.at(i).y) +
            fullscreenString /* + " @ " + int_to_str(resolutions.at(i).bpp) + " bpp"*/);
    button->sig_OnClick.connect(std::bind(&GraphicsPage::SetResolution, this, i));
    grid->AddView(button, row, col);

    if (i == 0)
      button->SetFocus();

    if (context_width == resolutions.at(i).x && context_height == resolutions.at(i).y &&
        fullscreen == resolutions.at(i).fullscreen) {
      button->SetFocus();
    }

    col++;
    if (col == 2) {
      col = 0;
      row++;
    }
  }

  grid->SetMaxVisibleRows(16);
  grid->UpdateLayout(0.5);

  frame->AddView(grid);
  FitSettingsFrameToGrid(frame, grid);
  grid->Show();

  // Back sits at the bottom of the fitted panel, centred.
  float frameX, frameY, frameWidth, frameHeight;
  frame->GetPosition(frameX, frameY);
  frame->GetSize(frameWidth, frameHeight);
  frame->SetSize(frameWidth, frameHeight + 5.0f);
  Gui2Button* backButton = new Gui2Button(windowManager, "button_settings_graphics_back", 35,
                                          frameY + frameHeight + 0.5f, 30, 3,
                                          Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });
  this->AddView(backButton);
  backButton->Show();

  this->Show();
}

GraphicsPage::~GraphicsPage() {}

void GraphicsPage::Process() {
  Gui2Page::Process();

  if (!autoAdvanceTriggered && MenuSmokeSettingsEnabled() &&
      MenuSmokeSettingsRoute() == "graphics" &&
      EnvironmentManager::GetInstance().GetTime_ms() >=
          pageCreatedTime_ms + kMenuSmokeSettingsQuitDelay_ms) {
    autoAdvanceTriggered = true;
    printf("[menu-smoke] Settings Graphics page reached successfully\n");
    GetMenuTask()->QuitGame();
  }
}

void GraphicsPage::SetResolution(int resIndex) {
  GetConfiguration()->SetBool("context_fullscreen", resolutions.at(resIndex).fullscreen);
  GetConfiguration()->SetInt("context_x", resolutions.at(resIndex).x);
  GetConfiguration()->SetInt("context_y", resolutions.at(resIndex).y);
  GetConfiguration()->SaveFile(GetConfigFilename());

  bg = new Gui2Frame(windowManager, "image_setresolution_bg", 0, 0, 100, 13, true);

  restartCaption1 =
      new Gui2Caption(windowManager, "caption_settings_resolution_info1", 0, 0, 100, 3,
                      Localization::GetInstance().Translate("graphics_restart_note"));
  restartCaption2 = new Gui2Caption(windowManager, "caption_settings_resolution_info2", 0, 0, 100,
                                    3, TR("graphics_restart_fallback1"));
  restartCaption3 = new Gui2Caption(windowManager, "caption_settings_resolution_info3", 0, 0, 100,
                                    3, TR("graphics_restart_fallback2"));
  restartCaption1->SetPosition(50 - restartCaption1->GetTextWidthPercent() * 0.5, 44);
  restartCaption2->SetPosition(50 - restartCaption2->GetTextWidthPercent() * 0.5, 48);
  restartCaption3->SetPosition(50 - restartCaption3->GetTextWidthPercent() * 0.5, 52);

  const float restartWidth =
      std::max({restartCaption1->GetTextWidthPercent(), restartCaption2->GetTextWidthPercent(),
                restartCaption3->GetTextWidthPercent()});
  bg->SetPosition(50 - restartWidth * 0.5 - 1, 43);
  bg->SetSize(restartWidth + 2, 13);

  captureKey = new Gui2CaptureKey(windowManager, "capturekey_settings_resolution");
  captureKey->sig_OnKey.connect([this](...) { GoBack(); });

  this->AddView(bg);
  this->AddView(restartCaption1);
  this->AddView(restartCaption2);
  this->AddView(restartCaption3);
  this->AddView(captureKey);
  bg->Show();
  restartCaption1->Show();
  restartCaption2->Show();
  restartCaption3->Show();
  captureKey->Show();
  captureKey->SetFocus();
}

// AUDIO MENU

AudioPage::AudioPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  Gui2Frame* frame = new Gui2Frame(windowManager, "frame_settings_audio", 15, 15, 70, 70, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_settings_audio", 2, 2, 66, 3,
                                       Localization::GetInstance().Translate("audio_title"));
  frame->AddView(title);
  title->Show();

  sliderVolume = new Gui2Slider(windowManager, "volumeslider", 0, 0, 36, 6,
                                Localization::GetInstance().Translate("audio_volume"));
  sliderVolume->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"), 0.5f);

  Gui2Button* backButton =
      new Gui2Button(windowManager, "button_settings_audio_back", 0, 0, 36, 3.5,
                     Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });

  Gui2Grid* grid = new Gui2Grid(windowManager, "volumegrid", 2, 8, 36, 35);

  grid->AddView(sliderVolume, 0, 0);
  grid->AddView(backButton, 1, 0);

  grid->UpdateLayout(0.5);

  sliderVolume->SetValue(clamp(GetConfiguration()->GetReal("audio_volume", 0.5f), 0.0f, 1.0f));
  UpdateVolumeCaption();
  sliderVolume->sig_OnChange.connect([this](Gui2Slider*) {
    GetConfiguration()->Set("audio_volume", sliderVolume->GetValue());
    UpdateVolumeCaption();
  });

  frame->AddView(grid);
  FitSettingsFrameToGrid(frame, grid);
  grid->Show();

  sliderVolume->SetFocus();

  frame->Show();

  this->Show();
}

AudioPage::~AudioPage() {}

void AudioPage::UpdateVolumeCaption() {
  sliderVolume->SetCaption(
      Localization::GetInstance().Translate("audio_volume") + " " +
      int_to_str(static_cast<int>(std::round(sliderVolume->GetValue() * 100))) + "%");
}

void AudioPage::Process() {
  Gui2Page::Process();

  if (!autoAdvanceTriggered && MenuSmokeSettingsEnabled() && MenuSmokeSettingsRoute() == "audio" &&
      EnvironmentManager::GetInstance().GetTime_ms() >=
          pageCreatedTime_ms + kMenuSmokeSettingsQuitDelay_ms) {
    autoAdvanceTriggered = true;
    printf("[menu-smoke] Settings Audio page reached successfully\n");
    GetMenuTask()->QuitGame();
  }
}

void AudioPage::Exit() {
  GetConfiguration()->Set("audio_volume", sliderVolume->GetValue());
  GetConfiguration()->SaveFile(GetConfigFilename());

  Gui2Page::Exit();
}

// LANGUAGE MENU (task 4.6 - localization scaffolding)

LanguagePage::LanguagePage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* frame = new Gui2Frame(windowManager, "frame_settings_language", 15, 15, 70, 70, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_language", 2, 2, 66, 3,
                                       Localization::GetInstance().Translate("language_title"));
  frame->AddView(title);
  title->Show();

  Gui2Caption* note = new Gui2Caption(windowManager, "caption_language_note", 2, 8, 66, 3,
                                      Localization::GetInstance().Translate("language_select"));
  frame->AddView(note);
  note->Show();

  const std::vector<std::string>& langs = Localization::GetAvailableLanguages();
  Gui2Grid* grid = new Gui2Grid(windowManager, "languagegrid", 2, 17, 66, 70);

  if (langs.empty()) {
    AddSettingsNotice(this, windowManager, "caption_language_empty", 40, TR("language_none_found"));
    Gui2Button* backButton = AddSettingsBackButton(this, windowManager, "button_language_back");
    backButton->SetFocus();
    this->Show();
    return;
  }

  for (int i = 0; i < static_cast<int>(langs.size()); ++i) {
    const std::string& code = langs[i];
    std::string displayName = Localization::GetLanguageDisplayName(code);
    // Append a marker to the currently active language
    if (code == Localization::GetInstance().GetCurrentLanguage()) {
      displayName += " *";
    }
    Gui2Button* btn =
        new Gui2Button(windowManager, "button_lang_" + code, 0, 0, 30, 3, displayName);
    btn->sig_OnClick.connect([this, code](...) { SelectLanguage(code); });
    grid->AddView(btn, i, 0);
    if (i == 0)
      btn->SetFocus();
  }

  Gui2Button* backButton = new Gui2Button(windowManager, "button_language_back", 0, 0, 30, 3,
                                          Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });
  grid->AddView(backButton, static_cast<int>(langs.size()), 0);

  grid->UpdateLayout(0.5);
  frame->AddView(grid);
  FitSettingsFrameToGrid(frame, grid);
  grid->Show();

  this->Show();
}

LanguagePage::~LanguagePage() {}

void LanguagePage::SelectLanguage(const std::string& languageCode) {
  Localization::GetInstance().Load(languageCode);
  GetConfiguration()->Set("locale_language", languageCode);
  GetConfiguration()->SaveFile(GetConfigFilename());
  // Recreate this page so the active-language marker refreshes.
  CreatePage(e_PageID_Language);
}
