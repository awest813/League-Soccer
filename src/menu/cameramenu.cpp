#include "cameramenu.hpp"

#include <algorithm>
#include <cctype>
#include <string>

#include "../main.hpp"
#include "utils/localization.hpp"

using namespace blunted;

namespace {

const char* PerspectiveLocaleKey(e_CameraPerspective perspective) {
  switch (perspective) {
    case e_CameraPerspective_Vertical:
      return "camera_perspective_vertical";
    case e_CameraPerspective_Player:
      return "camera_perspective_player";
    case e_CameraPerspective_Broadcast:
    default:
      return "camera_perspective_broadcast";
  }
}

// The fourth slider carries the same stored setting in every perspective but is
// named for what it does there: lateral Angle in Broadcast, adaptive Aim in
// Vertical and look-ahead distance in Player.
const char* AngleFactorLocaleKey(e_CameraPerspective perspective) {
  switch (perspective) {
    case e_CameraPerspective_Vertical:
      return "camera_aim";
    case e_CameraPerspective_Player:
      return "camera_lookahead";
    case e_CameraPerspective_Broadcast:
    default:
      return "camera_angle";
  }
}

}  // namespace

CameraPage::CameraPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      presetSelector(nullptr),
      cameraSelector(nullptr),
      currentPreset(e_CameraPreset::Custom),
      applyingPreset(false) {
  // The frame must be constructed (and its background image registered with the
  // scene) BEFORE the sliders, so the opaque Dark1 backdrop is drawn behind them
  // rather than on top of them. See the draw-order note on CameraFrame.
  // Use a blue-panel sized like the main in-game pause menu (Esc), grown taller
  // to fit the minimap controls below the camera and indicator-font rows, so the
  // whole control set fits inside the panel.
  CameraFrame* frame = new CameraFrame(windowManager, "camframe", 10, 5, 80, 90);
  this->AddView(frame);
  frame->Show();

  auto uppercaseLabel = [](const char* localeKey) {
    std::string text = TR(localeKey);
    std::transform(text.begin(), text.end(), text.begin(), ::toupper);
    return text;
  };

  sliderZoom = new Gui2Slider(windowManager, "camzoomslider", 0, 0, 27, 6, TR("camera_zoom"));
  sliderHeight = new Gui2Slider(windowManager, "camheightslider", 0, 0, 27, 6, TR("camera_height"));
  sliderFOV = new Gui2Slider(windowManager, "camfovslider", 0, 0, 27, 6, TR("camera_fov"));
  sliderAngleFactor =
      new Gui2Slider(windowManager, "camangleslider", 0, 0, 27, 6, TR("camera_angle"));
  sliderZoom->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                             _default_CameraZoom);
  sliderHeight->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                               _default_CameraHeight);
  sliderFOV->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                            _default_CameraFOV);
  sliderAngleFactor->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                    _default_CameraAngleFactor);

  // Two independent player-name font-size settings, snapped via the sliders'
  // quantization so no intermediate value is reachable. Labels are uppercased to
  // match the page's heading captions.
  // Player Indicator Font Size: the above-player name caption (5 steps).
  sliderPlayerIndicatorFont =
      new Gui2Slider(windowManager, "camplayerindicatorfontslider", 0, 0, 27, 6,
                     uppercaseLabel("camera_player_indicator_font_size"));
  sliderPlayerIndicatorFont->SetQuantization(5);
  // HUD Player Indicator Font Size: the bottom-corner active-player name
  // captions (3 steps).
  sliderHudIndicatorFont = new Gui2Slider(windowManager, "camhudindicatorfontslider", 0, 0, 27, 6,
                                          uppercaseLabel("camera_hud_player_indicator_font_size"));
  sliderHudIndicatorFont->SetQuantization(3);

  // Three minimap presentation settings, independent of the camera preset and
  // perspective. Defaults (Bottom / 100% / Horizontal) reproduce the historical
  // minimap.
  minimapPositionSelector =
      new Gui2Pulldown(windowManager, "cam_minimappositionselector", 0, 0, 56, 3);
  minimapPositionSelector->AddEntry(TR("minimap_position_bottom"), "minimap_position_bottom");
  minimapPositionSelector->AddEntry(TR("minimap_position_top"), "minimap_position_top");
  minimapPositionSelector->AddEntry(TR("minimap_position_left"), "minimap_position_left");
  minimapPositionSelector->AddEntry(TR("minimap_position_right"), "minimap_position_right");
  minimapPositionSelector->sig_OnChange.connect([this](...) { OnMinimapPositionChange(); });

  minimapSizeSelector = new Gui2Pulldown(windowManager, "cam_minimapsizeselector", 0, 0, 56, 3);
  for (int i = 0; i < kMinimapSizeCount; i++) {
    const std::string name = int_to_str(MinimapSizes()[i]);
    minimapSizeSelector->AddEntry(name + "%", name);
  }
  minimapSizeSelector->sig_OnChange.connect([this](...) { OnMinimapSizeChange(); });

  minimapOrientationSelector =
      new Gui2Pulldown(windowManager, "cam_minimaporientationselector", 0, 0, 56, 3);
  minimapOrientationSelector->AddEntry(TR("minimap_orientation_horizontal"),
                                       "minimap_orientation_horizontal");
  minimapOrientationSelector->AddEntry(TR("minimap_orientation_vertical"),
                                       "minimap_orientation_vertical");
  minimapOrientationSelector->sig_OnChange.connect([this](...) { OnMinimapOrientationChange(); });

  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_camera", 2, 2, 56, 3, TR("camera_title"));
  frame->AddView(title);
  title->Show();

  Gui2Grid* grid = new Gui2Grid(windowManager, "camgrid", 2, 6, 56, 62);

  BuildPresetSelector();
  BuildCameraSelector();
  // The Preset popup holds all ten entries without scrolling.
  presetSelector->SetMaxVisibleRows(10);

  // Vertical layout: each selector gets a full-width uppercase heading label on
  // the row above it, then the selector spans the same width as the slider rows.
  // Labels reuse the selector locale strings, uppercased to match the menu's
  // capitalization convention; the translations themselves are unchanged.
  //
  // A caption's font scales with its height_percent (zoomy = h / glyphHeight), so
  // the labels use the same ~2 height as the slider captions (sliderHeight*0.34 ≈
  // 2.04) to read as small headings, while the selectors keep their height-3
  // buttons for the larger selected/selectable item text.
  // A Gui2Caption renders its text at its own height, while a Gui2Button renders
  // its caption at (button height - 0.6). So the height-3 selector buttons and
  // popup entries render text at an effective 2.4. Keeping these headings at 2.0
  // (matching the slider-label captions at sliderHeight*0.34) makes them read
  // smaller than the selector text, restoring the intended hierarchy.
  constexpr float kCameraHeadingHeight = 2.0f;
  Gui2Caption* presetLabel = new Gui2Caption(windowManager, "caption_camera_preset", 0, 0, 56,
                                             kCameraHeadingHeight, uppercaseLabel("camera_preset"));
  Gui2Caption* cameraLabel =
      new Gui2Caption(windowManager, "caption_camera_camera", 0, 0, 56, kCameraHeadingHeight,
                      uppercaseLabel("camera_perspective"));
  Gui2Caption* minimapPositionLabel =
      new Gui2Caption(windowManager, "caption_minimap_position", 0, 0, 56, kCameraHeadingHeight,
                      uppercaseLabel("minimap_position"));
  Gui2Caption* minimapSizeLabel = new Gui2Caption(windowManager, "caption_minimap_size", 0, 0, 56,
                                                  kCameraHeadingHeight, uppercaseLabel("minimap_size"));
  Gui2Caption* minimapOrientationLabel =
      new Gui2Caption(windowManager, "caption_minimap_orientation", 0, 0, 56, kCameraHeadingHeight,
                      uppercaseLabel("minimap_orientation"));
  grid->AddView(presetLabel, 0, 0);
  grid->AddView(presetSelector, 1, 0);
  grid->AddView(cameraLabel, 2, 0);
  grid->AddView(cameraSelector, 3, 0);
  grid->AddView(sliderZoom, 4, 0);
  grid->AddView(sliderFOV, 5, 0);
  grid->AddView(sliderHeight, 6, 0);
  grid->AddView(sliderAngleFactor, 7, 0);
  grid->AddView(sliderPlayerIndicatorFont, 8, 0);
  grid->AddView(sliderHudIndicatorFont, 9, 0);
  grid->AddView(minimapPositionLabel, 10, 0);
  grid->AddView(minimapPositionSelector, 11, 0);
  grid->AddView(minimapSizeLabel, 12, 0);
  grid->AddView(minimapSizeSelector, 13, 0);
  grid->AddView(minimapOrientationLabel, 14, 0);
  grid->AddView(minimapOrientationSelector, 15, 0);

  Gui2Button* backButton = new Gui2Button(windowManager, "cam_button_back", 0, 0, 20, 3,
                                         Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });
  grid->AddView(backButton, 16, 0);

  frame->AddView(grid);
  grid->UpdateLayout(0.5);
  grid->Show();

  sliderZoom->sig_OnChange.connect([this](...) { OnManualChange(); });
  sliderHeight->sig_OnChange.connect([this](...) { OnManualChange(); });
  sliderFOV->sig_OnChange.connect([this](...) { OnManualChange(); });
  sliderAngleFactor->sig_OnChange.connect([this](...) { OnManualChange(); });
  // The two indicator font sizes are independent of camera preset/perspective,
  // so they deliberately do not route through OnManualChange (which would flip
  // the preset to Custom).
  sliderPlayerIndicatorFont->sig_OnChange.connect([this](...) { OnPlayerIndicatorFontChange(); });
  sliderHudIndicatorFont->sig_OnChange.connect([this](...) { OnHudIndicatorFontChange(); });
  this->sig_OnClose.connect([this](...) { OnClose(); });

  e_CameraPerspective perspective;
  float zoom, height, fov, angleFactor;
  ReadCameraFromConfig(perspective, zoom, height, fov, angleFactor);
  sliderZoom->SetValue(zoom);
  sliderHeight->SetValue(height);
  sliderFOV->SetValue(fov);
  sliderAngleFactor->SetValue(angleFactor);

  // Load both indicator font sizes from config (default 100% each). Independent
  // of the camera preset/perspective resolution below.
  {
    const int playerPosition = CameraPlayerIndicatorPositionFromPercent(
        GetConfiguration()->GetReal("camera_player_indicator_font_size", 100.0f));
    sliderPlayerIndicatorFont->SetValue((float)playerPosition / 4.0f);
    UpdatePlayerIndicatorFontValueText();

    const int hudPosition = CameraHudIndicatorPositionFromPercent(ReadHudIndicatorFontPercent());
    sliderHudIndicatorFont->SetValue((float)hudPosition / 2.0f);
    UpdateHudIndicatorFontValueText();
  }

  // Load the three minimap presentation settings (defaults reproduce the
  // historical minimap). Independent of the camera preset/perspective below.
  {
    minimapPositionSelector->SetSelectedByName(std::string("minimap_position_") +
                                               MinimapPositionName(SanitizeMinimapPosition(
                                                   GetConfiguration()->Get(kMinimapPositionKey, ""))));
    const int storedSize = SanitizeMinimapSize(
        GetConfiguration()->GetInt(kMinimapSizeKey, _default_MinimapSize));
    minimapSizeSelector->SetSelectedByName(int_to_str(storedSize));
    minimapOrientationSelector->SetSelectedByName(
        std::string("minimap_orientation_") +
        MinimapOrientationName(SanitizeMinimapOrientation(
            GetConfiguration()->Get(kMinimapOrientationKey, ""))));
  }

  // Initialization priority (new users default to Broadcast Standard, but an
  // existing user's saved camera is never overwritten) — see
  // ResolveInitialCameraPreset. The presence of the "camera_perspective" key
  // distinguishes "has saved camera config" from a first run: SelectPreset/
  // SelectCamera write it and OnClose persists it, so it exists for anyone who
  // has ever saved a camera setting.
  const Properties* config = GetConfiguration();
  const bool hasSavedCameraConfig = config->Exists("camera_perspective");
  currentPreset = ResolveInitialCameraPreset(
      hasSavedCameraConfig, config->Exists("camera_preset"),
      config->Exists("camera_preset") ? config->Get("camera_preset").c_str() : "", perspective,
      zoom, fov, height, angleFactor);
  if (hasSavedCameraConfig) {
    presetSelector->SetSelectedByName(GetCameraPreset(currentPreset).name);
    cameraSelector->SetSelectedByName(PerspectiveLocaleKey(perspective));
    SyncUI();
  } else {
    SelectPreset(e_CameraPreset::BroadcastStandard);
  }

  presetSelector->SetFocus();

  this->Show();
}

CameraPage::~CameraPage() {}

void CameraPage::BuildPresetSelector() {
  presetSelector = new Gui2Pulldown(windowManager, "cam_presetselector", 0, 0, 56, 3);
  for (const CameraPresetDef& preset : CameraPresets())
    presetSelector->AddEntry(TR(std::string("camera_preset_") + preset.localeKey), preset.name);
  presetSelector->sig_OnChange.connect(
      [this](...) { SelectPreset(SanitizeCameraPreset(presetSelector->GetSelected())); });
}

void CameraPage::BuildCameraSelector() {
  cameraSelector = new Gui2Pulldown(windowManager, "cam_cameraselector", 0, 0, 56, 3);
  cameraSelector->AddEntry(TR("camera_perspective_broadcast"), "camera_perspective_broadcast");
  cameraSelector->AddEntry(TR("camera_perspective_vertical"), "camera_perspective_vertical");
  cameraSelector->AddEntry(TR("camera_perspective_player"), "camera_perspective_player");
  cameraSelector->sig_OnChange.connect([this](...) {
    const std::string& selected = cameraSelector->GetSelected();
    if (selected == "camera_perspective_vertical")
      SelectCamera(e_CameraPerspective_Vertical);
    else if (selected == "camera_perspective_player")
      SelectCamera(e_CameraPerspective_Player);
    else
      SelectCamera(e_CameraPerspective_Broadcast);
  });
}

void CameraPage::SelectPreset(e_CameraPreset preset) {
  currentPreset = preset;
  const CameraPresetDef& def = GetCameraPreset(preset);

  applyingPreset = true;

  if (CameraPresetPinsPerspective(preset)) {
    GetConfiguration()->SetInt("camera_perspective", (int)def.perspective);
  }

  // Every preset except Custom pins a full slider bundle, so applying one
  // overwrites all four sliders (and selects the preset's camera).
  if (CameraPresetDefinesValue(def.zoom))
    sliderZoom->SetValue(def.zoom);
  if (CameraPresetDefinesValue(def.fov))
    sliderFOV->SetValue(def.fov);
  if (CameraPresetDefinesValue(def.height))
    sliderHeight->SetValue(def.height);
  if (CameraPresetDefinesValue(def.angleFactor))
    sliderAngleFactor->SetValue(def.angleFactor);

  UpdateCamera();
  applyingPreset = false;

  SyncUI();
}

void CameraPage::SelectCamera(e_CameraPerspective perspective) {
  GetConfiguration()->SetInt("camera_perspective", (int)perspective);
  e_CameraPerspective cfgPerspective;
  float zoom, height, fov, angleFactor;
  ReadCameraFromConfig(cfgPerspective, zoom, height, fov, angleFactor);
  ApplyCameraToMatch(perspective, zoom, height, fov, angleFactor);

  // Picking a camera by hand is a Custom setup; the applied slider values carry
  // over unchanged.
  currentPreset = e_CameraPreset::Custom;
  SyncUI();
}

void CameraPage::OnManualChange() {
  UpdateCamera();
  if (applyingPreset || currentPreset == e_CameraPreset::Custom)
    return;
  // Editing a slider by hand leaves the preset behind without resetting values.
  currentPreset = e_CameraPreset::Custom;
  SyncUI();
}

void CameraPage::SyncUI() {
  const e_CameraPerspective perspective = (e_CameraPerspective)GetConfiguration()->GetInt(
      "camera_perspective", _default_CameraPerspective);

  // Presets are starting configurations, not locked ones: the camera selector
  // and every slider stay enabled and editable under any preset, so the user
  // can tweak a preset's settings immediately. The displayed selections and the
  // mode-specific fourth-slider label follow the live perspective/preset.
  // SetSelectedByName only updates the caption (it does not emit sig_OnChange),
  // so refreshing the preset display here cannot re-enter SelectPreset.
  presetSelector->SetSelectedByName(GetCameraPreset(currentPreset).name);
  cameraSelector->SetSelectedByName(PerspectiveLocaleKey(perspective));
  sliderAngleFactor->SetCaption(TR(AngleFactorLocaleKey(perspective)));
}

void CameraPage::OnClose() {
  if (Verbose())
    printf("saving camera settings\n");
  GetConfiguration()->Set("camera_preset", std::string(GetCameraPreset(currentPreset).name));
  GetConfiguration()->SaveFile(GetConfigFilename());
}

void CameraPage::UpdateCamera() {
  GetConfiguration()->Set("camera_zoom", sliderZoom->GetValue());
  GetConfiguration()->Set("camera_height", sliderHeight->GetValue());
  GetConfiguration()->Set("camera_fov", sliderFOV->GetValue());
  GetConfiguration()->Set("camera_anglefactor", sliderAngleFactor->GetValue());
  e_CameraPerspective perspective;
  float zoom, height, fov, angleFactor;
  ReadCameraFromConfig(perspective, zoom, height, fov, angleFactor);
  ApplyCameraToMatch(perspective, sliderZoom->GetValue(), sliderHeight->GetValue(),
                     sliderFOV->GetValue(), sliderAngleFactor->GetValue());
}

void CameraPage::ReadCameraFromConfig(e_CameraPerspective& perspective, float& zoom, float& height,
                                      float& fov, float& angleFactor) const {
  // The config is the shared source of truth for both entry points; match.cpp
  // reads these same keys (with these same defaults) when a match starts.
  perspective = (e_CameraPerspective)GetConfiguration()->GetInt("camera_perspective",
                                                                _default_CameraPerspective);
  zoom = GetConfiguration()->GetReal("camera_zoom", _default_CameraZoom);
  height = GetConfiguration()->GetReal("camera_height", _default_CameraHeight);
  fov = GetConfiguration()->GetReal("camera_fov", _default_CameraFOV);
  angleFactor = GetConfiguration()->GetReal("camera_anglefactor", _default_CameraAngleFactor);
}

// The HUD player-indicator size reads the new key, falling back to the legacy
// key so existing users keep their previously selected size. Defaults to 100%.
float CameraPage::ReadHudIndicatorFontPercent() const {
  return ResolveCameraHudIndicatorPercent(
      GetConfiguration()->Exists("camera_hud_player_indicator_font_size"),
      GetConfiguration()->GetReal("camera_hud_player_indicator_font_size", 100.0f),
      GetConfiguration()->Exists(kCameraIndicatorFontSizeLegacyKey),
      GetConfiguration()->GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
}

float CameraPage::ReadHudIndicatorFontScaleFromConfig() const {
  return CameraHudIndicatorScale(
      CameraHudIndicatorPositionFromPercent(ReadHudIndicatorFontPercent()));
}

float CameraPage::ReadPlayerIndicatorFontScaleFromConfig() const {
  return CameraPlayerIndicatorScale(CameraPlayerIndicatorPositionFromPercent(
      GetConfiguration()->GetReal("camera_player_indicator_font_size", 100.0f)));
}

void CameraPage::OnHudIndicatorFontChange() {
  const int position = CameraHudIndicatorPositionFromValue(sliderHudIndicatorFont->GetValue());
  GetConfiguration()->Set("camera_hud_player_indicator_font_size",
                          (float)CameraHudIndicatorPercent(position));
  UpdateHudIndicatorFontValueText();
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshPlayerHUDIndicatorScale();
}

void CameraPage::OnPlayerIndicatorFontChange() {
  const int position =
      CameraPlayerIndicatorPositionFromValue(sliderPlayerIndicatorFont->GetValue());
  GetConfiguration()->Set("camera_player_indicator_font_size",
                          (float)CameraPlayerIndicatorPercent(position));
  UpdatePlayerIndicatorFontValueText();
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshPlayerIndicatorScale();
}

void CameraPage::UpdateHudIndicatorFontValueText() {
  const int position = CameraHudIndicatorPositionFromValue(sliderHudIndicatorFont->GetValue());
  sliderHudIndicatorFont->SetValueText(std::to_string(CameraHudIndicatorPercent(position)) + "%");
}

void CameraPage::UpdatePlayerIndicatorFontValueText() {
  const int position =
      CameraPlayerIndicatorPositionFromValue(sliderPlayerIndicatorFont->GetValue());
  sliderPlayerIndicatorFont->SetValueText(std::to_string(CameraPlayerIndicatorPercent(position)) +
                                          "%");
}

// The three minimap settings are independent of the camera preset/perspective
// and of each other, so each writes only its own key and pushes just that
// change onto the live match (mid-match, no restart needed).
void CameraPage::OnMinimapPositionChange() {
  const std::string& selected = minimapPositionSelector->GetSelected();
  GetConfiguration()->Set(kMinimapPositionKey, selected.substr(strlen("minimap_position_")));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshMinimapSettings();
}

void CameraPage::OnMinimapSizeChange() {
  const std::string& selected = minimapSizeSelector->GetSelected();
  GetConfiguration()->SetInt(kMinimapSizeKey, std::atoi(selected.c_str()));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshMinimapSettings();
}

void CameraPage::OnMinimapOrientationChange() {
  const std::string& selected = minimapOrientationSelector->GetSelected();
  GetConfiguration()->Set(kMinimapOrientationKey,
                          selected.substr(strlen("minimap_orientation_")));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshMinimapSettings();
}

void CameraPage::ApplyCameraToMatch(e_CameraPerspective perspective, float zoom, float height,
                                    float fov, float angleFactor) {
  // Pre-game (main menu) there is no live match; the next match reads the config
  // at startup. In-game, keep the running match in sync immediately.
  Match* match = GetGameTask()->GetMatch();
  if (!match)
    return;
  match->SetCameraPerspective(perspective);
  match->SetCameraParams(zoom, height, fov, angleFactor);
}
