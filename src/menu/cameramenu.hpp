#ifndef _HPP_MENU_INGAME_CAMERA
#define _HPP_MENU_INGAME_CAMERA

#include "menu/ingame/minimapsettings.hpp"
#include "onthepitch/camerapresets.hpp"
#include "utils/gui2/page.hpp"
#include "utils/gui2/widgets/button.hpp"
#include "utils/gui2/widgets/frame.hpp"
#include "utils/gui2/widgets/grid.hpp"
#include "utils/gui2/widgets/image.hpp"
#include "utils/gui2/widgets/pulldown.hpp"
#include "utils/gui2/widgets/root.hpp"
#include "utils/gui2/widgets/slider.hpp"
#include "utils/gui2/windowmanager.hpp"

using namespace blunted;

// Camera-menu backdrop. Identical Dark1 colour to the standard frame, but drawn
// fully opaque so the sliders are not washed out by the menu showing through a
// translucent panel.
class CameraFrame : public Gui2Frame {
public:
  CameraFrame(Gui2WindowManager* windowManager, const std::string& name, float x_percent,
              float y_percent, float width_percent, float height_percent)
      : Gui2Frame(windowManager, name, x_percent, y_percent, width_percent, height_percent, true) {
    DrawBackground();
    background->Show();
  }

protected:
  void DrawBackground() {
    int x, y, w, h;
    windowManager->GetCoordinates(x_percent, y_percent, width_percent, height_percent, x, y, w, h);
    Vector3 bgColor = windowManager->GetStyle()->GetColor(e_DecorationType_Dark1);
    background->GetImage2D()->DrawRectangle(0, 0, w, h, bgColor, 255);
    background->GetImage2D()->OnChange();
  }
};

class CameraPage : public Gui2Page {
public:
  CameraPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CameraPage();

  void OnClose();

  void UpdateCamera();

protected:
  void BuildPresetSelector();
  void BuildCameraSelector();
  void SelectPreset(e_CameraPreset preset);
  void SelectCamera(e_CameraPerspective perspective);
  void OnManualChange();
  void SyncUI();
  void OnHudIndicatorFontChange();
  void OnPlayerIndicatorFontChange();
  void OnMinimapPositionChange();
  void OnMinimapSizeChange();
  void OnMinimapOrientationChange();
  void OnMinimapHighlightChange();
  void OnMinimapPauseMenuChange();
  void OnHumanPlayerOpacityChange();
  void OnPlayerCamTurnDelayChange();
  void OnPlayerCamShortTurnReactionChange();
  void UpdateHudIndicatorFontValueText();
  void UpdatePlayerIndicatorFontValueText();

  // Reads the persisted camera (perspective + four sliders) from the
  // configuration, which is the single source of truth shared by both the
  // main-menu and in-game entry points. Lets the page open pre-game, where no
  // Match instance exists.
  void ReadCameraFromConfig(e_CameraPerspective& perspective, float& zoom, float& height,
                            float& fov, float& angleFactor) const;
  // Reads the persisted HUD player-indicator font scale from the config (100%
  // when absent, falling back to the legacy key for existing users). Independent
  // of camera preset/perspective.
  float ReadHudIndicatorFontScaleFromConfig() const;
  // The stored HUD player-indicator percentage (new key, falling back to the
  // legacy key; 100% when neither is present).
  float ReadHudIndicatorFontPercent() const;
  // Reads the persisted above-player indicator font scale from the config
  // (100% when absent). Independent of camera preset/perspective.
  float ReadPlayerIndicatorFontScaleFromConfig() const;
  // Pushes the given camera onto the live match, if one exists (in-game). The
  // config is always written separately; pre-game the next match picks the config
  // up at startup.
  void ApplyCameraToMatch(e_CameraPerspective perspective, float zoom, float height, float fov,
                          float angleFactor);

  Gui2Pulldown* presetSelector;
  Gui2Pulldown* cameraSelector;
  Gui2Pulldown* minimapPositionSelector;
  Gui2Pulldown* minimapSizeSelector;
  Gui2Pulldown* minimapOrientationSelector;
  Gui2Pulldown* minimapHighlightSelector;
  Gui2Pulldown* minimapPauseSelector;
  Gui2Pulldown* humanPlayerOpacitySelector;
  Gui2Pulldown* playerCamTurnDelaySelector;
  Gui2Pulldown* playerCamShortTurnReactionSelector;

  Gui2Slider* sliderZoom;
  Gui2Slider* sliderHeight;
  Gui2Slider* sliderFOV;
  Gui2Slider* sliderAngleFactor;
  Gui2Slider* sliderPlayerIndicatorFont;
  Gui2Slider* sliderHudIndicatorFont;

  e_CameraPreset currentPreset;
  bool applyingPreset;  // guards against programmatic slider updates counting as manual edits
};

#endif
