#include "cameramenu.hpp"

#include <algorithm>
#include <cctype>
#include <string>

#include "../main.hpp"
#include "utils/localization.hpp"

using namespace blunted;

namespace {

// Width of each of the page's two columns (CAMERA / HUD), in window-percent. This
// matches the rendered width of the camera sliders (27), which is the widest
// control that must keep its full size. Sizing every CAMERA/HUD control to this
// width makes each column exactly as wide as its contents need, so no space is
// wasted between the columns. Captions and pulldown entries auto-shrink their text
// to fit (see Gui2Caption), so narrower selectors/labels still render fully.
constexpr float kCameraColumnWidth = 27.0f;

// Placement of the Back button, which sits on the frame below the two-column grid
// rather than inside it (a grid cell cannot span both columns). It is centred across
// the overall page width: the panel is 80 wide, so a 20-wide button at frame x=30
// spans 30..50 and is centred on the panel's centre (40). The vertical position
// clears the bottom of the grid's content: the grid spans frame y 2..75 (15 HUD rows
// after adding the Human Player Opacity label + selector), its final HUD slider
// occupies y 68.5..74.5, so Back at y=76 (one ~4-unit menu-row pitch below the old
// 70, which overlapped that slider) leaves a clear gap and stays inside the 90-tall
// frame.
constexpr float kBackButtonX = 30.0f;
constexpr float kBackButtonY = 76.0f;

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

// One column of the Camera & HUD page. The CAMERA and HUD columns are TWO
// separate single-column grids rather than two columns of one grid, so each
// column's rows are sized independently: the base Gui2Grid sets every row's
// height to the tallest control in that row across ALL its columns, which
// previously stretched the HUD column's minimap label/selector rows (height 2/3)
// to match the CAMERA column's tall sliders (height 6) that happened to share the
// same row index, adding large vertical gaps around Minimap Orientation and
// Minimap Highlight Active. Independent grids keep every column compact.
//
// This subclass intercepts the horizontal moves on the non-slider pulldown
// entries (which ignore LEFT/RIGHT while closed, so the grid sees them) to jump
// to the top entry of the opposite column, and hands focus to the page's Back
// button (which lives below both grids, outside them) when the user moves DOWN
// off the bottom of this column. Everything else -- slider value adjustment
// (sliders consume LEFT/RIGHT before the grid ever sees it) and UP/DOWN within
// the column -- is left to the base implementation.
class CameraMenuGrid : public Gui2Grid {
public:
  CameraMenuGrid(Gui2WindowManager* windowManager, const std::string& name, float x_percent,
                 float y_percent, float width_percent, float height_percent)
      : Gui2Grid(windowManager, name, x_percent, y_percent, width_percent, height_percent) {}

  // rightColumnTop: where RIGHT from this column lands (top of the neighbouring
  // column). leftColumnTop: where LEFT from this column lands. A direction with
  // no target (e.g. RIGHT from the right-most column) simply falls through.
  void SetColumnSwitchTargets(Gui2View* rightColumnTop, Gui2View* leftColumnTop) {
    rightColumnTop_ = rightColumnTop;
    leftColumnTop_ = leftColumnTop;
  }

  // backButton: the page's Back button, placed below both grids. DOWN off the
  // bottom of this column moves focus to it.
  void SetBackButton(Gui2View* backButton) { backButton_ = backButton; }

  virtual void ProcessWindowingEvent(WindowingEvent* event) override {
    // Sync selectedRow/selectedCol to whichever view currently holds focus (same as
    // the base), so the column check below always reflects the real focused control.
    for (unsigned int i = 0; i < container.size(); i++) {
      if (container.at(i).view->IsInFocusPath()) {
        selectedRow = container.at(i).row;
        selectedCol = container.at(i).col;
        break;
      }
    }

    const Vector3 direction = event->GetDirection();
    const bool right = direction.coords[0] > 0.75f;
    const bool left = direction.coords[0] < -0.75f;
    const bool down = direction.coords[1] > 0.75f;
    if (right || left) {
      Gui2View* focused = GetSelectedView();
      // Only the closed pulldowns act as column switches; a focused slider never
      // reaches here (it consumes LEFT/RIGHT to change its value).
      if (focused && dynamic_cast<Gui2Pulldown*>(focused) != nullptr) {
        Gui2View* target = right ? rightColumnTop_ : leftColumnTop_;
        if (target) {
          target->SetFocus();
          switchDelay_ms = 0;
          event->Accept();
          return;
        }
      }
    }
    // DOWN off the bottom of this column reaches the Back button, which sits below
    // the grids and is not part of this column's vertical sequence. The base grid
    // would run off its last row and just Ignore() the event, so intercept it here
    // whenever the focused control is already on this column's last row.
    if (down && backButton_ && selectedRow >= LastContentRow()) {
      backButton_->SetFocus();
      switchDelay_ms = 0;
      event->Accept();
      return;
    }
    Gui2Grid::ProcessWindowingEvent(event);
  }

protected:
  // The highest row that holds a control in this (single-column) grid.
  int LastContentRow() const {
    int last = -1;
    for (const GridContainer& cell : container) {
      if (cell.row > last)
        last = cell.row;
    }
    return last;
  }

  Gui2View* rightColumnTop_ = nullptr;
  Gui2View* leftColumnTop_ = nullptr;
  Gui2View* backButton_ = nullptr;
};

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

  // Four minimap presentation settings, independent of the camera preset and
  // perspective. Defaults (Bottom / 100% / Horizontal / On) reproduce the
  // historical minimap.
  minimapPositionSelector =
      new Gui2Pulldown(windowManager, "cam_minimappositionselector", 0, 0, kCameraColumnWidth, 3);
  minimapPositionSelector->AddEntry(TR("minimap_position_bottom"), "minimap_position_bottom");
  minimapPositionSelector->AddEntry(TR("minimap_position_top"), "minimap_position_top");
  minimapPositionSelector->AddEntry(TR("minimap_position_left"), "minimap_position_left");
  minimapPositionSelector->AddEntry(TR("minimap_position_right"), "minimap_position_right");
  minimapPositionSelector->sig_OnChange.connect([this](...) { OnMinimapPositionChange(); });

  minimapSizeSelector =
      new Gui2Pulldown(windowManager, "cam_minimapsizeselector", 0, 0, kCameraColumnWidth, 3);
  for (int i = 0; i < kMinimapSizeCount; i++) {
    const std::string name = int_to_str(MinimapSizes()[i]);
    minimapSizeSelector->AddEntry(name + "%", name);
  }
  minimapSizeSelector->sig_OnChange.connect([this](...) { OnMinimapSizeChange(); });

  minimapOrientationSelector = new Gui2Pulldown(windowManager, "cam_minimaporientationselector", 0,
                                                0, kCameraColumnWidth, 3);
  minimapOrientationSelector->AddEntry(TR("minimap_orientation_horizontal"),
                                       "minimap_orientation_horizontal");
  minimapOrientationSelector->AddEntry(TR("minimap_orientation_vertical"),
                                       "minimap_orientation_vertical");
  minimapOrientationSelector->sig_OnChange.connect([this](...) { OnMinimapOrientationChange(); });

  // Whether active players get the yellow minimap ring: never, always (the
  // historical behaviour), or always except the CPU-controlled active player.
  minimapHighlightSelector =
      new Gui2Pulldown(windowManager, "cam_minimaphighlightselector", 0, 0, kCameraColumnWidth, 3);
  minimapHighlightSelector->AddEntry(TR("minimap_highlight_off"), "minimap_highlight_off");
  minimapHighlightSelector->AddEntry(TR("minimap_highlight_on"), "minimap_highlight_on");
  minimapHighlightSelector->AddEntry(TR("minimap_highlight_on_except_cpu"),
                                     "minimap_highlight_on_except_cpu");
  minimapHighlightSelector->sig_OnChange.connect([this](...) { OnMinimapHighlightChange(); });

  // Whether the in-game pause menu embeds its own minimap preview. On (the default)
  // reproduces the current behaviour; Off leaves the pause menu's minimap area empty.
  // Independent of the four HUD minimap settings above: it governs only whether the
  // pause menu builds its preview, never the on-pitch radar's presentation.
  minimapPauseSelector =
      new Gui2Pulldown(windowManager, "cam_minimappauseselector", 0, 0, kCameraColumnWidth, 3);
  minimapPauseSelector->AddEntry(TR("minimap_pause_menu_on"), "minimap_pause_menu_on");
  minimapPauseSelector->AddEntry(TR("minimap_pause_menu_off"), "minimap_pause_menu_off");
  minimapPauseSelector->sig_OnChange.connect([this](...) { OnMinimapPauseMenuChange(); });

  // Human Player Opacity: how opaque the followed human-controlled player's body
  // is when the Player camera is active, to keep it from obstructing the pitch in
  // a close third-person / first-person-like view. Five discrete steps; 100%
  // (the default) reproduces the normal fully-opaque appearance. Independent of
  // the camera preset/perspective and of the minimap settings.
  humanPlayerOpacitySelector = new Gui2Pulldown(windowManager, "cam_humanplayeropacityselector", 0,
                                                0, kCameraColumnWidth, 3);
  humanPlayerOpacitySelector->AddEntry(TR("human_player_opacity_100"), "100");
  humanPlayerOpacitySelector->AddEntry(TR("human_player_opacity_75"), "75");
  humanPlayerOpacitySelector->AddEntry(TR("human_player_opacity_50"), "50");
  humanPlayerOpacitySelector->AddEntry(TR("human_player_opacity_25"), "25");
  humanPlayerOpacitySelector->AddEntry(TR("human_player_opacity_0"), "0");
  humanPlayerOpacitySelector->sig_OnChange.connect([this](...) { OnHumanPlayerOpacityChange(); });

  // Player camera turn behaviour (ball-carrier camera). Turn delay: how long a
  // qualifying large (>45 deg) turn stays pending before the camera accepts it
  // (Off = immediately). Short turn reaction: whether sub-threshold (<45 deg)
  // turns are accepted immediately. Both are independent of the camera preset /
  // perspective and of each other; defaults reproduce the historical behaviour
  // (1-second delay, short turns ignored).
  playerCamTurnDelaySelector = new Gui2Pulldown(windowManager, "cam_playercamturndelayselector", 0,
                                                0, kCameraColumnWidth, 3);
  playerCamTurnDelaySelector->AddEntry(TR("player_camera_turn_delay_off"), "0");
  playerCamTurnDelaySelector->AddEntry(TR("player_camera_turn_delay_500"), "500");
  playerCamTurnDelaySelector->AddEntry(TR("player_camera_turn_delay_1000"), "1000");
  playerCamTurnDelaySelector->sig_OnChange.connect([this](...) { OnPlayerCamTurnDelayChange(); });

  playerCamShortTurnReactionSelector = new Gui2Pulldown(
      windowManager, "cam_playercamshortturnreactionselector", 0, 0, kCameraColumnWidth, 3);
  playerCamShortTurnReactionSelector->AddEntry(TR("player_camera_short_turn_reaction_off"), "0");
  playerCamShortTurnReactionSelector->AddEntry(TR("player_camera_short_turn_reaction_on"), "1");
  playerCamShortTurnReactionSelector->sig_OnChange.connect(
      [this](...) { OnPlayerCamShortTurnReactionChange(); });

  BuildPresetSelector();
  BuildCameraSelector();
  // The Preset popup holds all eleven entries (Custom, three Broadcast, three
  // Vertical, 1st Person, and the three 3rd-person presets) at once, so the full
  // list is visible without scrolling.
  presetSelector->SetMaxVisibleRows(11);

  // Two-column layout. The left CAMERA column keeps every existing camera control
  // in its original order; the right HUD column holds the four minimap settings and
  // the pause-menu minimap toggle under a new HUD heading. Each column gets a
  // larger-font heading caption on its top row (matching the previous page title's
  // treatment), and each setting keeps a smaller uppercase heading label on the row
  // above its selector.
  //
  // A caption's font scales with its height_percent (zoomy = h / glyphHeight), so
  // the column headings use height 3 (the previous page title's size, slightly
  // larger than a setting label) while the per-setting labels use ~2 to read as
  // small headings. A Gui2Caption renders its text at its own height, while a
  // Gui2Button renders its caption at (button height - 0.6), so the height-3
  // selector buttons and popup entries render text at an effective 2.4; keeping the
  // setting labels at 2.0 makes them read smaller than the selector text, restoring
  // the intended hierarchy.
  constexpr float kCameraHeadingHeight = 2.0f;
  constexpr float kColumnHeadingHeight = 3.0f;
  Gui2Caption* cameraHeading =
      new Gui2Caption(windowManager, "caption_camera", 0, 0, kCameraColumnWidth,
                      kColumnHeadingHeight, TR("camera_title"));
  Gui2Caption* hudHeading = new Gui2Caption(windowManager, "caption_hud", 0, 0, kCameraColumnWidth,
                                            kColumnHeadingHeight, TR("hud_title"));
  Gui2Caption* presetLabel =
      new Gui2Caption(windowManager, "caption_camera_preset", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("camera_preset"));
  Gui2Caption* cameraLabel =
      new Gui2Caption(windowManager, "caption_camera_camera", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("camera_perspective"));
  Gui2Caption* minimapPositionLabel =
      new Gui2Caption(windowManager, "caption_minimap_position", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("minimap_position"));
  Gui2Caption* minimapSizeLabel =
      new Gui2Caption(windowManager, "caption_minimap_size", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("minimap_size"));
  Gui2Caption* minimapOrientationLabel =
      new Gui2Caption(windowManager, "caption_minimap_orientation", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("minimap_orientation"));
  Gui2Caption* minimapHighlightLabel =
      new Gui2Caption(windowManager, "caption_minimap_highlight", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("minimap_highlight_active"));
  Gui2Caption* minimapPauseLabel =
      new Gui2Caption(windowManager, "caption_minimap_pause", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("minimap_pause_menu"));
  Gui2Caption* humanPlayerOpacityLabel =
      new Gui2Caption(windowManager, "caption_human_player_opacity", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("human_player_opacity"));
  Gui2Caption* playerCamTurnDelayLabel =
      new Gui2Caption(windowManager, "caption_player_camera_turn_delay", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("player_camera_turn_delay"));
  Gui2Caption* playerCamShortTurnReactionLabel = new Gui2Caption(
      windowManager, "caption_player_camera_short_turn_reaction", 0, 0, kCameraColumnWidth,
      kCameraHeadingHeight, uppercaseLabel("player_camera_short_turn_reaction"));
  // Heading labels for the two player-indicator font-size sliders, which live at the
  // bottom of the HUD column (the sliders themselves carry a built-in value caption,
  // so unlike the pulldown settings they do not need a separate selector row).
  Gui2Caption* playerIndicatorLabel =
      new Gui2Caption(windowManager, "caption_player_indicator", 0, 0, kCameraColumnWidth,
                      kCameraHeadingHeight, uppercaseLabel("camera_player_indicator_font_size"));
  Gui2Caption* hudIndicatorLabel = new Gui2Caption(
      windowManager, "caption_hud_indicator", 0, 0, kCameraColumnWidth, kCameraHeadingHeight,
      uppercaseLabel("camera_hud_player_indicator_font_size"));

  // Two SEPARATE single-column grids (one per column) rather than one two-column
  // grid, so each column's row heights are computed independently. A shared grid
  // sizes every row to the tallest control across both columns (see
  // CalculateGridLayout), which stretched the HUD column's compact minimap
  // label/selector rows (height 2/3) to match the CAMERA column's tall sliders
  // (height 6) sharing the same row index, adding large vertical gaps around Minimap
  // Orientation and Minimap Highlight Active. Independent grids keep both columns
  // compact. Each grid is one kCameraColumnWidth-wide column; they are anchored at
  // the panel's left inner edge (frame x=2) and immediately after it (frame x=30), so
  // the on-screen column positions match the previous shared grid exactly (CAMERA
  // content at frame x=2.5, HUD content at frame x=30.5).
  constexpr float kGridWidth = kCameraColumnWidth + 1.0f;  // column + one margin
  CameraMenuGrid* cameraGrid = new CameraMenuGrid(windowManager, "camgrid", 2, 2, kGridWidth, 50);
  CameraMenuGrid* hudGrid = new CameraMenuGrid(windowManager, "hudgrid", 30, 2, kGridWidth, 66);

  // Left column -- CAMERA (existing controls, original order, minus the two
  // indicator-font sliders which live in the HUD column).
  cameraGrid->AddView(cameraHeading, 0, 0);
  cameraGrid->AddView(presetLabel, 1, 0);
  cameraGrid->AddView(presetSelector, 2, 0);
  cameraGrid->AddView(cameraLabel, 3, 0);
  cameraGrid->AddView(cameraSelector, 4, 0);
  cameraGrid->AddView(sliderZoom, 5, 0);
  cameraGrid->AddView(sliderFOV, 6, 0);
  cameraGrid->AddView(sliderHeight, 7, 0);
  cameraGrid->AddView(sliderAngleFactor, 8, 0);
  // The two player-camera turn-behaviour settings close out the CAMERA column.
  cameraGrid->AddView(playerCamTurnDelayLabel, 9, 0);
  cameraGrid->AddView(playerCamTurnDelaySelector, 10, 0);
  cameraGrid->AddView(playerCamShortTurnReactionLabel, 11, 0);
  cameraGrid->AddView(playerCamShortTurnReactionSelector, 12, 0);

  // Right column -- HUD (the four minimap presentation settings, then the pause-menu
  // minimap toggle, then the human-player-opacity and the two indicator-font
  // sliders). Each row keeps its own compact height now that this column is sized
  // independently of the CAMERA sliders.
  hudGrid->AddView(hudHeading, 0, 0);
  hudGrid->AddView(minimapPositionLabel, 1, 0);
  hudGrid->AddView(minimapPositionSelector, 2, 0);
  hudGrid->AddView(minimapSizeLabel, 3, 0);
  hudGrid->AddView(minimapSizeSelector, 4, 0);
  hudGrid->AddView(minimapOrientationLabel, 5, 0);
  hudGrid->AddView(minimapOrientationSelector, 6, 0);
  hudGrid->AddView(minimapHighlightLabel, 7, 0);
  hudGrid->AddView(minimapHighlightSelector, 8, 0);
  hudGrid->AddView(minimapPauseLabel, 9, 0);
  hudGrid->AddView(minimapPauseSelector, 10, 0);
  hudGrid->AddView(humanPlayerOpacityLabel, 11, 0);
  hudGrid->AddView(humanPlayerOpacitySelector, 12, 0);
  hudGrid->AddView(playerIndicatorLabel, 13, 0);
  hudGrid->AddView(sliderPlayerIndicatorFont, 14, 0);
  hudGrid->AddView(hudIndicatorLabel, 15, 0);
  hudGrid->AddView(sliderHudIndicatorFont, 16, 0);

  // Back sits below the two-column grid as a separate, centred control so it belongs
  // to neither column's vertical navigation. A grid cell cannot span both columns
  // (AddView has no col-span), and a full-width cell would inflate a column, so Back
  // is placed on the frame just under the grid, horizontally centred across the
  // page. Its size (20x3), caption and click behaviour are unchanged. DOWN off the
  // bottom of either column moves focus to it (CameraMenuGrid::SetBackButton); from
  // Back, LEFT/RIGHT/UP bubble up to the page's spatial navigation, which moves focus
  // back into the nearest column control, so Back is never a dead end.
  Gui2Button* backButton =
      new Gui2Button(windowManager, "cam_button_back", kBackButtonX, kBackButtonY, 20, 3,
                     Localization::GetInstance().Translate("action_back"));
  backButton->sig_OnClick.connect([this](...) { GoBack(); });
  frame->AddView(backButton);
  backButton->Show();

  // Horizontal column switching: RIGHT from a CAMERA-column pulldown jumps to the top
  // of the HUD column (Minimap Position); LEFT from a HUD-column pulldown jumps to
  // the top of the CAMERA column (Camera Preset). Each grid only needs the one
  // neighbour it borders, so the opposite target is left null.
  cameraGrid->SetColumnSwitchTargets(minimapPositionSelector, nullptr);
  hudGrid->SetColumnSwitchTargets(nullptr, presetSelector);
  cameraGrid->SetBackButton(backButton);
  hudGrid->SetBackButton(backButton);

  frame->AddView(cameraGrid);
  frame->AddView(hudGrid);
  cameraGrid->UpdateLayout(0.5);
  hudGrid->UpdateLayout(0.5);
  cameraGrid->Show();
  hudGrid->Show();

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

  // Load the four minimap presentation settings (defaults reproduce the
  // historical minimap, with highlighting On). Independent of the camera
  // preset/perspective below.
  {
    minimapPositionSelector->SetSelectedByName(
        std::string("minimap_position_") + MinimapPositionName(SanitizeMinimapPosition(
                                               GetConfiguration()->Get(kMinimapPositionKey, ""))));
    const int storedSize =
        SanitizeMinimapSize(GetConfiguration()->GetInt(kMinimapSizeKey, _default_MinimapSize));
    minimapSizeSelector->SetSelectedByName(int_to_str(storedSize));
    minimapOrientationSelector->SetSelectedByName(
        std::string("minimap_orientation_") +
        MinimapOrientationName(
            SanitizeMinimapOrientation(GetConfiguration()->Get(kMinimapOrientationKey, ""))));
    minimapHighlightSelector->SetSelectedByName(
        std::string("minimap_highlight_") +
        MinimapHighlightModeName(
            SanitizeMinimapHighlightMode(GetConfiguration()->Get(kMinimapHighlightActiveKey, ""))));

    // Pause-menu minimap toggle (default On = current behaviour). Independent of
    // the four HUD presentation settings above.
    minimapPauseSelector->SetSelectedByName(ResolveMinimapPauseMenu(GetConfiguration())
                                                ? "minimap_pause_menu_on"
                                                : "minimap_pause_menu_off");

    // Human Player Opacity (default 100% = fully opaque, the historical look).
    const int storedOpacity = SanitizeHumanPlayerOpacity(
        GetConfiguration()->GetInt(kHumanPlayerOpacityKey, _default_HumanPlayerOpacity));
    humanPlayerOpacitySelector->SetSelectedByName(int_to_str(storedOpacity));

    // Player camera turn behaviour (defaults reproduce the historical behaviour:
    // a 1-second large-turn delay and short turns ignored).
    const int storedTurnDelay = SanitizePlayerCamTurnDelay(
        GetConfiguration()->GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay));
    playerCamTurnDelaySelector->SetSelectedByName(int_to_str(storedTurnDelay));
    const int storedShortTurn = SanitizePlayerCamShortTurnReaction(GetConfiguration()->GetInt(
        kPlayerCamShortTurnReactionKey, _default_PlayerCameraShortTurnReaction));
    playerCamShortTurnReactionSelector->SetSelectedByName(int_to_str(storedShortTurn));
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
  // Width matches the CAMERA column so this selector does not inflate the column
  // (and its yellow selection background) beyond the actual control width. Text
  // auto-shrinks to fit; the pulled-down popup keeps its own on-screen clamping.
  presetSelector =
      new Gui2Pulldown(windowManager, "cam_presetselector", 0, 0, kCameraColumnWidth, 3);
  for (const CameraPresetDef& preset : CameraPresets())
    presetSelector->AddEntry(TR(std::string("camera_preset_") + preset.localeKey), preset.name);
  presetSelector->sig_OnChange.connect(
      [this](...) { SelectPreset(SanitizeCameraPreset(presetSelector->GetSelected())); });
}

void CameraPage::BuildCameraSelector() {
  // Same width as the preset selector: matches the CAMERA column so neither selector
  // inflates the column width or its yellow selection background.
  cameraSelector =
      new Gui2Pulldown(windowManager, "cam_cameraselector", 0, 0, kCameraColumnWidth, 3);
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

  // Human Player Opacity: every named preset pins a percentage (1st Person dims the
  // followed player so it does not obstruct the pitch), while Custom leaves the
  // current value alone. Applying it updates the config, the pulldown display, and
  // the live match immediately, exactly as a manual selection would.
  if (CameraPresetDefinesOpacity(def.humanPlayerOpacity)) {
    GetConfiguration()->SetInt(kHumanPlayerOpacityKey, def.humanPlayerOpacity);
    humanPlayerOpacitySelector->SetSelectedByName(int_to_str(def.humanPlayerOpacity));
    if (Match* match = GetGameTask()->GetMatch())
      match->RefreshHumanPlayerOpacity();
  }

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

// The four minimap settings are independent of the camera preset/perspective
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
  GetConfiguration()->Set(kMinimapOrientationKey, selected.substr(strlen("minimap_orientation_")));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshMinimapSettings();
}

void CameraPage::OnMinimapHighlightChange() {
  const std::string& selected = minimapHighlightSelector->GetSelected();
  GetConfiguration()->Set(kMinimapHighlightActiveKey,
                          selected.substr(strlen("minimap_highlight_")));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshMinimapSettings();
}

// The pause-menu minimap toggle only decides whether the pause menu builds its
// embedded preview; it never affects the on-pitch HUD radar, so there is nothing
// to push onto a live match here. The value is read when the pause menu is next
// opened (IngamePage), and persisted with the rest of the camera/HUD settings on
// page close.
void CameraPage::OnMinimapPauseMenuChange() {
  const bool enabled = minimapPauseSelector->GetSelected() == "minimap_pause_menu_on";
  GetConfiguration()->SetBool(kMinimapPauseMenuKey, enabled);
}

void CameraPage::OnHumanPlayerOpacityChange() {
  // The pulldown entries are named by their percentage, so the selection is the
  // stored value directly. Write it and push the new opacity onto the live match
  // immediately (mid-match, no restart needed).
  const std::string& selected = humanPlayerOpacitySelector->GetSelected();
  GetConfiguration()->SetInt(kHumanPlayerOpacityKey, std::atoi(selected.c_str()));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshHumanPlayerOpacity();
}

// The two player-camera turn-behaviour settings are independent of the camera
// preset/perspective and of each other, so each writes only its own key and
// pushes just that change onto the live match (mid-match, no restart needed).
void CameraPage::OnPlayerCamTurnDelayChange() {
  // Entries are named by their delay in milliseconds ("0" == Off).
  const std::string& selected = playerCamTurnDelaySelector->GetSelected();
  GetConfiguration()->SetInt(kPlayerCamTurnDelayKey,
                             SanitizePlayerCamTurnDelay(std::atoi(selected.c_str())));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshPlayerCameraTurnSettings();
}

void CameraPage::OnPlayerCamShortTurnReactionChange() {
  // Entries are named "0" (Off) / "1" (On).
  const std::string& selected = playerCamShortTurnReactionSelector->GetSelected();
  GetConfiguration()->SetInt(kPlayerCamShortTurnReactionKey,
                             SanitizePlayerCamShortTurnReaction(std::atoi(selected.c_str())));
  if (Match* match = GetGameTask()->GetMatch())
    match->RefreshPlayerCameraTurnSettings();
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
