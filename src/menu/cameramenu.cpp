#include "cameramenu.hpp"

#include "../main.hpp"
#include "utils/localization.hpp"

using namespace blunted;

CameraPage::CameraPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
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

  Gui2Frame* frame = new Gui2Frame(windowManager, "camframe", 20, 20, 60, 60, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_camera", 2, 2, 56, 3, TR("camera_title"));
  frame->AddView(title);
  title->Show();

  Gui2Grid* grid = new Gui2Grid(windowManager, "camgrid", 2, 6, 56, 28);

  grid->AddView(sliderZoom, 0, 0);
  grid->AddView(sliderHeight, 0, 1);
  grid->AddView(sliderFOV, 1, 0);
  grid->AddView(sliderAngleFactor, 1, 1);

  grid->UpdateLayout(0.5);

  sliderZoom->sig_OnChange.connect([this](...) { UpdateCamera(); });
  sliderHeight->sig_OnChange.connect([this](...) { UpdateCamera(); });
  sliderFOV->sig_OnChange.connect([this](...) { UpdateCamera(); });
  sliderAngleFactor->sig_OnChange.connect([this](...) { UpdateCamera(); });
  this->sig_OnClose.connect([this](...) { OnClose(); });

  Gui2Button* backButton = new Gui2Button(windowManager, "cam_button_back", 0, 0, 30, 3,
                                          Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });

  buttonPerspective = new Gui2Button(windowManager, "cam_perspective", 0, 0, 30, 3, "");
  buttonPerspective->sig_OnClick.connect([this](...) { CyclePerspective(); });

  buttonPresetStandard = new Gui2Button(windowManager, "cam_preset_standard", 0, 0, 30, 3,
                                        TR("camera_preset_standard"));
  buttonPresetWidescreen = new Gui2Button(windowManager, "cam_preset_widescreen", 0, 0, 30, 3,
                                          TR("camera_preset_widescreen"));
  buttonPresetUltrawide = new Gui2Button(windowManager, "cam_preset_ultrawide", 0, 0, 30, 3,
                                         TR("camera_preset_ultrawide"));

  buttonPresetStandard->sig_OnClick.connect([this](...) { ApplyPreset(0.5f, 0.3f, 0.4f, 0.0f); });
  buttonPresetWidescreen->sig_OnClick.connect([this](...) { ApplyPreset(0.6f, 0.2f, 0.5f, 0.1f); });
  buttonPresetUltrawide->sig_OnClick.connect([this](...) { ApplyPreset(0.7f, 0.15f, 0.6f, 0.2f); });

  Gui2Grid* presetGrid = new Gui2Grid(windowManager, "cam_presetgrid", 2, 36, 56, 22);
  presetGrid->AddView(buttonPerspective, 0, 0);
  presetGrid->AddView(buttonPresetStandard, 1, 0);
  presetGrid->AddView(buttonPresetWidescreen, 2, 0);
  presetGrid->AddView(buttonPresetUltrawide, 3, 0);
  presetGrid->AddView(backButton, 4, 0);
  presetGrid->UpdateLayout(0.5);

  frame->AddView(presetGrid);
  presetGrid->Show();

  frame->AddView(grid);
  grid->Show();

  sliderZoom->SetFocus();

  float zoom, height, fov, angleFactor;
  GetGameTask()->GetMatch()->GetCameraParams(zoom, height, fov, angleFactor);

  sliderZoom->SetValue(zoom);
  sliderHeight->SetValue(height);
  sliderFOV->SetValue(fov);
  sliderAngleFactor->SetValue(angleFactor);

  UpdatePerspectiveUI();

  this->Show();
}

CameraPage::~CameraPage() {}

void CameraPage::ApplyPreset(float zoom, float height, float fov, float angleFactor) {
  // The presets are Broadcast-specific parameter bundles; they are disabled (and
  // inert) while Vertical is selected.
  if (GetGameTask()->GetMatch()->GetCameraPerspective() != e_CameraPerspective_Broadcast)
    return;
  sliderZoom->SetValue(zoom);
  sliderHeight->SetValue(height);
  sliderFOV->SetValue(fov);
  sliderAngleFactor->SetValue(angleFactor);
  UpdateCamera();
}

void CameraPage::CyclePerspective() {
  Match* match = GetGameTask()->GetMatch();
  // Broadcast -> Vertical -> Player -> Broadcast
  e_CameraPerspective next;
  switch (match->GetCameraPerspective()) {
    case e_CameraPerspective_Broadcast:
      next = e_CameraPerspective_Vertical;
      break;
    case e_CameraPerspective_Vertical:
      next = e_CameraPerspective_Player;
      break;
    default:
      next = e_CameraPerspective_Broadcast;
      break;
  }
  match->SetCameraPerspective(next);
  // Persist alongside the slider settings; saved to file on page close.
  GetConfiguration()->SetInt("camera_perspective", (int)next);
  UpdatePerspectiveUI();
}

void CameraPage::UpdatePerspectiveUI() {
  e_CameraPerspective perspective = GetGameTask()->GetMatch()->GetCameraPerspective();
  bool isBroadcast = (perspective == e_CameraPerspective_Broadcast);

  const char* perspectiveKey = "camera_perspective_broadcast";
  if (perspective == e_CameraPerspective_Vertical)
    perspectiveKey = "camera_perspective_vertical";
  else if (perspective == e_CameraPerspective_Player)
    perspectiveKey = "camera_perspective_player";
  buttonPerspective->SetCaption(std::string(TR("camera_perspective")) + ": " + TR(perspectiveKey));

  // Mode-specific meaning for the fourth slider (same stored setting). In
  // Broadcast it is the classic lateral "Angle" pan; in Vertical it is the
  // adaptive "Aim" strength; in Player it is the look-ahead distance ahead of
  // the controlled player.
  const char* fourthKey = "camera_angle";
  if (perspective == e_CameraPerspective_Vertical)
    fourthKey = "camera_aim";
  else if (perspective == e_CameraPerspective_Player)
    fourthKey = "camera_lookahead";
  sliderAngleFactor->SetCaption(TR(fourthKey));

  // The three presets are tuned for the Broadcast view only; gray them out (and
  // make them non-clickable) in Vertical and Player mode. The Back button stays
  // enabled.
  buttonPresetStandard->SetActive(isBroadcast);
  buttonPresetWidescreen->SetActive(isBroadcast);
  buttonPresetUltrawide->SetActive(isBroadcast);
}

void CameraPage::OnClose() {
  if (Verbose())
    printf("saving camera settings\n");
  GetConfiguration()->SaveFile(GetConfigFilename());
}

void CameraPage::UpdateCamera() {
  GetConfiguration()->Set("camera_zoom", sliderZoom->GetValue());
  GetConfiguration()->Set("camera_height", sliderHeight->GetValue());
  GetConfiguration()->Set("camera_fov", sliderFOV->GetValue());
  GetConfiguration()->Set("camera_anglefactor", sliderAngleFactor->GetValue());
  GetGameTask()->GetMatch()->SetCameraParams(sliderZoom->GetValue(), sliderHeight->GetValue(),
                                             sliderFOV->GetValue(), sliderAngleFactor->GetValue());
}
