#ifndef _HPP_ONTHEPITCH_CAMERAPRESETS
#define _HPP_ONTHEPITCH_CAMERAPRESETS

#include <cmath>
#include <string>
#include <vector>

#include "cameraperspective.hpp"

namespace blunted {

// Camera-menu presets. A preset is a named shortcut that selects a camera
// perspective and, except for Custom, a fixed set of slider values. Slider
// values here are the normalized 0..1 slider positions the menu edits, not
// physical measurements.
// Menu order: Custom first (the default selection), then the three Broadcast
// presets, then the Vertical/Player presets. The enum value order MUST match the
// vector order below, because GetCameraPreset indexes the vector by enum value.
enum class e_CameraPreset {
  Custom = 0,
  BroadcastStandard,
  BroadcastWidescreen,
  BroadcastUltrawide,
  VerticalHigh,
  VerticalMedium,
  VerticalLow,
  FirstPersonLike,
  ThirdPersonLow,
  ThirdPersonMedium,
  ThirdPersonHigh
};

// Sentinel meaning "leave this slider at its current value" (used by Custom,
// which pins no camera and changes no slider).
const float kCameraPresetKeepValue = -1.0f;

// Sentinel meaning "leave the Human Player Opacity setting at its current value"
// (used by Custom, which pins no opacity). Every other preset pins a concrete
// percentage so selecting it always yields a known player-body opacity.
const int kCameraPresetKeepOpacity = -1;

struct CameraPresetDef {
  e_CameraPreset id;
  const char* name;       // stable, non-localized identifier used for persistence
  const char* localeKey;  // suffix of the camera_preset_<localeKey> translation key
  e_CameraPerspective perspective;
  float zoom;
  float fov;
  float height;
  float angleFactor;  // Angle / Aim / Look-ahead, depending on the perspective
  // Human Player Opacity percentage (one of the pulldown's discrete steps) this
  // preset applies, or kCameraPresetKeepOpacity to leave the current value alone.
  int humanPlayerOpacity;
};

// Menu order matches the enum above: Custom first (the default selection), then
// the three Broadcast presets, then the Vertical/Player presets. The three
// Broadcast presets all select the Broadcast camera with their own fixed slider
// bundle (values recovered from the original per-preset ApplyPreset calls).
inline const std::vector<CameraPresetDef>& CameraPresets() {
  static const std::vector<CameraPresetDef> presets = {
      {e_CameraPreset::Custom, "Custom", "custom", e_CameraPerspective_Broadcast,
       kCameraPresetKeepValue, kCameraPresetKeepValue, kCameraPresetKeepValue,
       kCameraPresetKeepValue, kCameraPresetKeepOpacity},
      {e_CameraPreset::BroadcastStandard, "Broadcast Standard", "broadcast_standard",
       e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f, 100},
      {e_CameraPreset::BroadcastWidescreen, "Broadcast Widescreen", "broadcast_widescreen",
       e_CameraPerspective_Broadcast, 0.60f, 0.20f, 0.50f, 0.10f, 100},
      {e_CameraPreset::BroadcastUltrawide, "Broadcast Ultrawide", "broadcast_ultrawide",
       e_CameraPerspective_Broadcast, 0.70f, 0.15f, 0.60f, 0.20f, 100},
      {e_CameraPreset::VerticalHigh, "Vertical High", "vertical_high", e_CameraPerspective_Vertical,
       0.86f, 0.14f, 0.86f, 0.70f, 100},
      {e_CameraPreset::VerticalMedium, "Vertical Medium", "vertical_medium",
       e_CameraPerspective_Vertical, 0.86f, 0.44f, 0.18f, 0.88f, 100},
      {e_CameraPreset::VerticalLow, "Vertical Low", "vertical_low", e_CameraPerspective_Vertical,
       0.86f, 0.66f, 0.14f, 0.90f, 100},
      {e_CameraPreset::FirstPersonLike, "1st Person Like", "firstperson",
       e_CameraPerspective_Player, 1.00f, 0.00f, 0.08f, 0.88f, 25},
      {e_CameraPreset::ThirdPersonLow, "3rd Person Low", "thirdperson_low",
        e_CameraPerspective_Player, 0.74f, 0.28f, 0.12f, 0.88f, 100},
      {e_CameraPreset::ThirdPersonMedium, "3rd Person Medium", "thirdperson_medium",
        e_CameraPerspective_Player, 0.74f, 0.28f, 0.32f, 0.88f, 100},
      {e_CameraPreset::ThirdPersonHigh, "3rd Person High", "thirdperson_high",
        e_CameraPerspective_Player, 0.74f, 0.28f, 0.70f, 0.88f, 100},
  };
  return presets;
}

inline const CameraPresetDef& GetCameraPreset(e_CameraPreset id) {
  return CameraPresets().at(static_cast<size_t>(id));
}

// A slider position set by a preset is already a valid menu value (the menu
// quantizes to 51 steps, so every preset value lands on a step).
inline bool CameraPresetDefinesValue(float value) {
  return value != kCameraPresetKeepValue;
}

// A preset either pins a concrete Human Player Opacity percentage or leaves the
// current one alone (Custom). Mirrors CameraPresetDefinesValue for the opacity.
inline bool CameraPresetDefinesOpacity(int value) {
  return value != kCameraPresetKeepOpacity;
}

// The Custom preset never pins a perspective; its camera is whatever the user
// selected. The Broadcast presets all select Broadcast.
inline bool CameraPresetPinsPerspective(e_CameraPreset id) {
  return id != e_CameraPreset::Custom;
}

// Tolerance when comparing a stored slider value to a preset value. Menu
// sliders quantize to 1/50, so stored values land exactly on preset values; the
// tolerance only absorbs float round-off from the configuration.
const float kCameraPresetMatchTolerance = 0.01f;

inline bool CameraPresetValueMatches(float stored, float preset) {
  return std::fabs(stored - preset) <= kCameraPresetMatchTolerance;
}

// Resolves a stored preset identifier. Missing, unrecognized or renamed values
// fall back to Custom, which leaves the camera and sliders fully editable.
inline e_CameraPreset SanitizeCameraPreset(const std::string& name) {
  for (const CameraPresetDef& preset : CameraPresets()) {
    if (name == preset.name)
      return preset.id;
  }
  return e_CameraPreset::Custom;
}

// Decides which preset an existing configuration corresponds to, so loading a
// saved camera setup shows a matching preset instead of resetting it. A config
// matches a fixed-value preset when its perspective and every slider equal that
// preset's values. Custom is returned when nothing matches.
inline e_CameraPreset MatchCameraPreset(e_CameraPerspective perspective, float zoom, float fov,
                                        float height, float angleFactor) {
  for (const CameraPresetDef& preset : CameraPresets()) {
    if (preset.id == e_CameraPreset::Custom)
      continue;
    if (!CameraPresetDefinesValue(preset.zoom))
      continue;  // keep-value presets are not value-matchable
    if (preset.perspective != perspective)
      continue;
    if (CameraPresetValueMatches(zoom, preset.zoom) && CameraPresetValueMatches(fov, preset.fov) &&
        CameraPresetValueMatches(height, preset.height) &&
        CameraPresetValueMatches(angleFactor, preset.angleFactor))
      return preset.id;
  }
  return e_CameraPreset::Custom;
}

// Resolves the preset the Camera menu should show when it opens, honouring the
// initialization priority:
//   1. A saved preset identifier is authoritative -> restore it.
//   2. A saved camera config without a preset identifier (older config) keeps the
//      saved camera/sliders and infers the matching preset, else Custom.
//   3. No saved camera config (first run) -> Broadcast Standard, the new-user
//      default. Broadcast Standard is never applied when a saved config exists.
// Pure so the priority can be tested without the GUI. hasSavedCameraConfig mirrors
// the presence of the "camera_perspective" key the menu writes on every save.
inline e_CameraPreset ResolveInitialCameraPreset(bool hasSavedCameraConfig, bool hasSavedPresetName,
                                                 const char* savedPresetName,
                                                 e_CameraPerspective perspective, float zoom,
                                                 float fov, float height, float angleFactor) {
  if (!hasSavedCameraConfig)
    return e_CameraPreset::BroadcastStandard;
  if (hasSavedPresetName)
    return SanitizeCameraPreset(savedPresetName);
  return MatchCameraPreset(perspective, zoom, fov, height, angleFactor);
}

// The mutable camera-menu state a preset acts on: the selected perspective, the
// four slider positions, and the Human Player Opacity percentage. Kept separate
// from the widgets so the preset rules can be reasoned about (and tested) without
// the GUI.
struct CameraMenuState {
  e_CameraPerspective perspective;
  float zoom;
  float fov;
  float height;
  float angleFactor;
  int humanPlayerOpacity = _default_HumanPlayerOpacity;
};

// Applies a preset to the menu state. Fixed-value presets select their camera,
// overwrite every slider, and pin their Human Player Opacity. Custom keeps the
// current sliders and opacity and pins no camera at all (whatever the user chose
// stays).
inline void ApplyCameraPreset(e_CameraPreset id, CameraMenuState& state) {
  const CameraPresetDef& preset = GetCameraPreset(id);
  if (CameraPresetPinsPerspective(id))
    state.perspective = preset.perspective;
  if (CameraPresetDefinesValue(preset.zoom))
    state.zoom = preset.zoom;
  if (CameraPresetDefinesValue(preset.fov))
    state.fov = preset.fov;
  if (CameraPresetDefinesValue(preset.height))
    state.height = preset.height;
  if (CameraPresetDefinesValue(preset.angleFactor))
    state.angleFactor = preset.angleFactor;
  if (CameraPresetDefinesOpacity(preset.humanPlayerOpacity))
    state.humanPlayerOpacity = preset.humanPlayerOpacity;
}

// Presets are starting configurations, not locked ones: selecting a preset
// applies its camera and slider values but leaves every control editable, so
// the user can adjust the result immediately. Any manual camera or slider
// change simply falls back to Custom while keeping the applied values.

// The two player-name font-size settings are separate controls on the camera
// page. Each slider quantizes to N positions; each position maps to a text
// scale. They drive two distinct displays:
//   * HUD Player Indicator Font Size -> the bottom-corner active-player name
//     captions in Gui2PlayerHUD (3 steps: 100/150/200%).
//   * Player Indicator Font Size -> the above-player name caption drawn by
//     Player::Put2D (5 steps: 100/150/200/250/300%).
inline int CameraHudIndicatorPositionFromValue(float sliderValue) {
  int position = (int)std::lround(sliderValue * 2.0f);
  if (position < 0)
    position = 0;
  if (position > 2)
    position = 2;
  return position;
}

inline float CameraHudIndicatorScale(int position) {
  static const float kScales[3] = {1.0f, 1.5f, 2.0f};
  if (position < 0)
    position = 0;
  if (position > 2)
    position = 2;
  return kScales[position];
}

inline int CameraHudIndicatorPercent(int position) {
  return (int)std::lround(CameraHudIndicatorScale(position) * 100.0f);
}

// The bottom-corner HUD player-name captions grow in place when their font size is
// raised. Gui2Caption::Put vertically CENTERS the rendered glyph inside the caption
// box (dstRect.y = (boxH - textH) / 2), in a coordinate system where +y is DOWNWARD.
// So the visible glyph's downward displacement is the sum of two effects:
//   * the caption box top moving by `offset`, and
//   * the box itself growing by g = (newH - baseH), which drops the centered glyph
//     by g/2.
//   visibleGlyphDisplacement = offset + g/2
// We want the VISIBLE TEXT to move down by exactly 20% of the glyph-height growth:
//   desired = 0.20 * g
// Solving for the box-top offset:
//   offset = 0.20*g - g/2 = (0.20 - 0.5)*g = -0.30*g
// The returned value is that box-top offset to ADD to the caption's stored top y. It
// is NEGATIVE (up) because the box's own growth already carries the centered glyph
// down by half the growth; a full +0.20*g offset would overshoot to 0.70*g.
// Resulting visible-glyph displacement:
//   100% -> g = 0    -> 0            (geometry unchanged)
//   150% -> g = 0.5H -> 0.100H downward
//   200% -> g = 1.0H -> 0.200H downward
inline float CameraHudIndicatorVerticalAdjustment(float baseHeight, float newHeight) {
  const float kDesiredGlyphDisplacement = 0.20f;
  const float growth = newHeight - baseHeight;
  const float centeringContribution = 0.5f * growth;  // box growth drops centered glyph by g/2
  return kDesiredGlyphDisplacement * growth - centeringContribution;
}

inline int CameraHudIndicatorPositionFromPercent(float percent) {
  for (int position = 2; position >= 0; position--) {
    if (percent >= CameraHudIndicatorPercent(position) - 0.5f)
      return position;
  }
  return 0;
}

inline int CameraPlayerIndicatorPositionFromValue(float sliderValue) {
  int position = (int)std::lround(sliderValue * 4.0f);
  if (position < 0)
    position = 0;
  if (position > 4)
    position = 4;
  return position;
}

inline float CameraPlayerIndicatorScale(int position) {
  static const float kScales[5] = {1.0f, 1.5f, 2.0f, 2.5f, 3.0f};
  if (position < 0)
    position = 0;
  if (position > 4)
    position = 4;
  return kScales[position];
}

inline int CameraPlayerIndicatorPercent(int position) {
  return (int)std::lround(CameraPlayerIndicatorScale(position) * 100.0f);
}

inline int CameraPlayerIndicatorPositionFromPercent(float percent) {
  for (int position = 4; position >= 0; position--) {
    if (percent >= CameraPlayerIndicatorPercent(position) - 0.5f)
      return position;
  }
  return 0;
}

// The HUD player-indicator size was originally stored under this key. It has
// been renamed to camera_hud_player_indicator_font_size, but existing configs
// that only have the old key must keep their previously selected size.
inline const char* const kCameraIndicatorFontSizeLegacyKey = "camera_indicator_font_size";

// Resolves the stored HUD player-indicator percentage, preferring the renamed
// key (hasNew) over the legacy one (legacyPercent). Returns 100% when neither
// was stored. Keeps the backward-compat rule in one place for the menu and HUD.
inline float ResolveCameraHudIndicatorPercent(bool hasNew, float newPercent, bool hasLegacy,
                                              float legacyPercent) {
  if (hasNew)
    return newPercent;
  if (hasLegacy)
    return legacyPercent;
  return 100.0f;
}

}  // namespace blunted

#endif
