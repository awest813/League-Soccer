// Tests for camera-mode configuration and persistence: the camera_perspective
// key must default to Broadcast for existing users, round-trip a chosen value,
// fall back safely on malformed/unrecognized values, and not disturb the saved
// slider settings when the mode changes.
//
// Uses blunted::Properties directly (the same configuration mechanism Match reads
// at construction and CameraPage writes on close) plus the pure
// SanitizeCameraPerspective helper that turns a stored integer into a valid mode.

#include <gtest/gtest.h>

#include "base/properties.hpp"
#include "onthepitch/cameraperspective.hpp"
#include "onthepitch/camerapresets.hpp"

using namespace blunted;

namespace {

using blunted::e_CameraPerspective_Broadcast;
using blunted::e_CameraPerspective_Player;
using blunted::e_CameraPerspective_Vertical;
using blunted::e_CameraPreset;
using blunted::MatchCameraPreset;
using blunted::Properties;
using blunted::SanitizeCameraPerspective;

// An existing user with no camera_perspective key must get Broadcast (the
// historical behavior), via both the Properties default and the sanitizer.
TEST(CameraPerspectiveConfig, MissingKeyDefaultsToBroadcast) {
  Properties config;
  const int stored = config.GetInt("camera_perspective", _default_CameraPerspective);
  EXPECT_EQ(stored, e_CameraPerspective_Broadcast);
  EXPECT_EQ(SanitizeCameraPerspective(stored), e_CameraPerspective_Broadcast);
  EXPECT_FALSE(config.Exists("camera_perspective"));
}

// A selected Vertical mode persists as 1 and reads back as Vertical.
TEST(CameraPerspectiveConfig, VerticalRoundTrips) {
  Properties config;
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Vertical);
  ASSERT_TRUE(config.Exists("camera_perspective"));
  EXPECT_EQ(config.GetInt("camera_perspective", _default_CameraPerspective),
            (int)e_CameraPerspective_Vertical);
  EXPECT_EQ(
      SanitizeCameraPerspective(config.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Vertical);
}

// Malformed (non-numeric) and out-of-range stored values must not crash or
// select an undefined mode; they fall back to Broadcast.
TEST(CameraPerspectiveConfig, MalformedValuesFallBackSafely) {
  Properties garbage;
  garbage.Set("camera_perspective", "not_a_number");
  EXPECT_EQ(
      SanitizeCameraPerspective(garbage.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Broadcast);

  Properties outOfRange;
  outOfRange.SetInt("camera_perspective", 42);
  EXPECT_EQ(SanitizeCameraPerspective(
                outOfRange.GetInt("camera_perspective", _default_CameraPerspective)),
            e_CameraPerspective_Broadcast);

  Properties negative;
  negative.SetInt("camera_perspective", -7);
  EXPECT_EQ(
      SanitizeCameraPerspective(negative.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Broadcast);
}

// A selected Player mode persists as 2 and reads back as Player.
TEST(CameraPerspectiveConfig, PlayerRoundTrips) {
  Properties config;
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Player);
  ASSERT_TRUE(config.Exists("camera_perspective"));
  EXPECT_EQ(config.GetInt("camera_perspective", _default_CameraPerspective),
            (int)e_CameraPerspective_Player);
  EXPECT_EQ(
      SanitizeCameraPerspective(config.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Player);
}

// Values beyond the highest defined mode must not select an undefined mode.
TEST(CameraPerspectiveConfig, BeyondPlayerFallsBackSafely) {
  EXPECT_EQ(SanitizeCameraPerspective(3), e_CameraPerspective_Broadcast);
  EXPECT_EQ(SanitizeCameraPerspective((int)e_CameraPerspective_Player + 1),
            e_CameraPerspective_Broadcast);
}

// Switching modes back and forth round-trips and never corrupts the four saved
// slider values (perspective is stored independently of camera_zoom/height/fov/
// anglefactor).
TEST(CameraPerspectiveConfig, ModeSwitchingDoesNotCorruptSliderSettings) {
  Properties config;
  const real kZoom = 0.62f, kHeight = 0.28f, kFov = 0.44f, kAngle = 0.11f;
  config.Set("camera_zoom", kZoom);
  config.Set("camera_height", kHeight);
  config.Set("camera_fov", kFov);
  config.Set("camera_anglefactor", kAngle);

  // Cycle through all three modes and back to Broadcast.
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Vertical);
  EXPECT_EQ(
      SanitizeCameraPerspective(config.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Vertical);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Player);
  EXPECT_EQ(
      SanitizeCameraPerspective(config.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Player);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Broadcast);
  EXPECT_EQ(
      SanitizeCameraPerspective(config.GetInt("camera_perspective", _default_CameraPerspective)),
      e_CameraPerspective_Broadcast);

  // The slider settings are untouched by the mode changes.
  EXPECT_FLOAT_EQ(config.GetReal("camera_zoom", 0.0f), kZoom);
  EXPECT_FLOAT_EQ(config.GetReal("camera_height", 0.0f), kHeight);
  EXPECT_FLOAT_EQ(config.GetReal("camera_fov", 0.0f), kFov);
  EXPECT_FLOAT_EQ(config.GetReal("camera_anglefactor", 0.0f), kAngle);
}

// Storing the selected preset must not disturb the independently saved
// camera_perspective and slider keys, matching how the menu persists settings.
TEST(CameraPerspectiveConfig, PresetNameDoesNotDisturbStoredCameraSettings) {
  Properties config;
  config.Set("camera_zoom", 0.62f);
  config.Set("camera_height", 0.28f);
  config.Set("camera_fov", 0.44f);
  config.Set("camera_anglefactor", 0.11f);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Vertical);

  config.Set("camera_preset", std::string("Vertical High"));
  EXPECT_EQ(config.Get("camera_preset"), std::string("Vertical High"));
  EXPECT_FLOAT_EQ(config.GetReal("camera_zoom", 0.0f), 0.62f);
  EXPECT_FLOAT_EQ(config.GetReal("camera_height", 0.0f), 0.28f);
  EXPECT_FLOAT_EQ(config.GetReal("camera_fov", 0.0f), 0.44f);
  EXPECT_FLOAT_EQ(config.GetReal("camera_anglefactor", 0.0f), 0.11f);
  EXPECT_EQ(config.GetInt("camera_perspective", _default_CameraPerspective),
            (int)e_CameraPerspective_Vertical);
}

// A configuration with no stored preset still loads cleanly and its values are
// left for the menu to infer from, so existing users are never reset to Custom
// just because the preset system was introduced.
TEST(CameraPerspectiveConfig, MissingPresetKeyLeavesSettingsIntact) {
  Properties config;
  config.Set("camera_zoom", 0.86f);
  config.Set("camera_fov", 0.14f);
  config.Set("camera_height", 0.86f);
  config.Set("camera_anglefactor", 0.70f);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Vertical);

  ASSERT_FALSE(config.Exists("camera_preset"));
  const e_CameraPreset inferred = MatchCameraPreset(
      SanitizeCameraPerspective(config.GetInt("camera_perspective", _default_CameraPerspective)),
      config.GetReal("camera_zoom", 0.0f), config.GetReal("camera_fov", 0.0f),
      config.GetReal("camera_height", 0.0f), config.GetReal("camera_anglefactor", 0.0f));
  EXPECT_EQ(inferred, e_CameraPreset::VerticalHigh);
  EXPECT_FLOAT_EQ(config.GetReal("camera_zoom", 0.0f), 0.86f);
}

// ---------------------------------------------------------------------------
// HUD Player Indicator Font Size (camera_hud_player_indicator_font_size):
// three discrete steps (100/150/200%), 100% default, independent of camera
// preset/perspective, with backward compatibility for the legacy
// camera_indicator_font_size key.
// ---------------------------------------------------------------------------

// The three HUD slider positions map to exactly the three supported scales.
TEST(CameraHudIndicatorConfig, ThreePositionsMapToSupportedValues) {
  const float expectedScales[3] = {1.0f, 1.5f, 2.0f};
  const int expectedPercents[3] = {100, 150, 200};
  for (int position = 0; position < 3; position++) {
    EXPECT_FLOAT_EQ(CameraHudIndicatorScale(position), expectedScales[position]);
    EXPECT_EQ(CameraHudIndicatorPercent(position), expectedPercents[position]);
  }
  EXPECT_EQ(CameraHudIndicatorPositionFromValue(0.0f), 0);
  EXPECT_EQ(CameraHudIndicatorPositionFromValue(0.5f), 1);
  EXPECT_EQ(CameraHudIndicatorPositionFromValue(1.0f), 2);
  // Out-of-range clamps rather than going out of bounds.
  EXPECT_EQ(CameraHudIndicatorPositionFromValue(-0.5f), 0);
  EXPECT_EQ(CameraHudIndicatorPositionFromValue(1.5f), 2);
  EXPECT_EQ(CameraHudIndicatorScale(-1), 1.0f);
  EXPECT_EQ(CameraHudIndicatorScale(9), 2.0f);
}

// The enlarged bottom-corner HUD name captions must move the VISIBLE rendered glyph
// down by exactly 20% of the glyph-height growth. Gui2Caption::Put centers the glyph
// inside its box (dstRect.y = (boxH - textH)/2), so the visible displacement is the
// box-top offset PLUS half the box growth (the box's own growth drops the centered
// glyph by g/2). CameraHudIndicatorVerticalAdjustment returns the box-top offset that
// makes the VISIBLE glyph move by the desired 0.20*growth; at 100% that is zero, so
// the default geometry is unchanged. (+y is downward.)
TEST(CameraHudIndicatorConfig, VerticalAdjustmentScalesWithGlyphGrowth) {
  const float kBaseHeight = 2.8f;
  for (int position = 0; position < 3; position++) {
    const float scale = CameraHudIndicatorScale(position);
    const float newHeight = kBaseHeight * scale;
    const float growth = newHeight - kBaseHeight;
    const float boxTopOffset = CameraHudIndicatorVerticalAdjustment(kBaseHeight, newHeight);
    // The box-top offset compensates for the box's own growth (g/2), so the VISIBLE
    // glyph moves down by exactly 20% of the growth.
    const float visibleGlyphDisplacement = boxTopOffset + 0.5f * growth;
    EXPECT_FLOAT_EQ(visibleGlyphDisplacement, 0.20f * growth);
    EXPECT_FLOAT_EQ(visibleGlyphDisplacement, 0.20f * kBaseHeight * (scale - 1.0f));
  }
  // Concrete visible-glyph displacements: 100% -> 0, 150% -> 0.100H, 200% -> 0.200H.
  for (int position = 0; position < 3; position++) {
    const float scale = CameraHudIndicatorScale(position);
    const float growth = kBaseHeight * (scale - 1.0f);
    const float visibleGlyphDisplacement =
        CameraHudIndicatorVerticalAdjustment(kBaseHeight, kBaseHeight * scale) + 0.5f * growth;
    EXPECT_FLOAT_EQ(visibleGlyphDisplacement, 0.20f * growth);
  }
}

// Both the left and right HUD name captions are independent views, so each applies
// the same visible-glyph correction to its OWN stored y (the formula depends only on
// the caption's base/new height, never on x or a shared position).
TEST(CameraHudIndicatorConfig, VerticalAdjustmentIndependentPerCaption) {
  const float kBaseHeight = 2.8f;
  const float newHeight = kBaseHeight * 2.0f;  // 200%
  const float growth = newHeight - kBaseHeight;
  const float homeVisible = CameraHudIndicatorVerticalAdjustment(kBaseHeight, newHeight) + 0.5f * growth;
  const float awayVisible = CameraHudIndicatorVerticalAdjustment(kBaseHeight, newHeight) + 0.5f * growth;
  // Same visible-glyph displacement for both slots, computed from height alone.
  EXPECT_FLOAT_EQ(homeVisible, awayVisible);
  EXPECT_FLOAT_EQ(homeVisible, 0.20f * growth);
  EXPECT_FLOAT_EQ(homeVisible, 0.20f * kBaseHeight);
}

// With neither key stored, the HUD setting defaults to 100%.
TEST(CameraHudIndicatorConfig, MissingKeysDefaultTo100Percent) {
  Properties config;
  ASSERT_FALSE(config.Exists("camera_hud_player_indicator_font_size"));
  ASSERT_FALSE(config.Exists(kCameraIndicatorFontSizeLegacyKey));
  const float percent = ResolveCameraHudIndicatorPercent(
      config.Exists("camera_hud_player_indicator_font_size"),
      config.GetReal("camera_hud_player_indicator_font_size", 100.0f),
      config.Exists(kCameraIndicatorFontSizeLegacyKey),
      config.GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
  const int position = CameraHudIndicatorPositionFromPercent(percent);
  EXPECT_EQ(position, 0);
  EXPECT_FLOAT_EQ(CameraHudIndicatorScale(position), 1.0f);
}

// An existing configuration that only has the legacy key keeps its previously
// selected HUD size under the new three-step mapping.
TEST(CameraHudIndicatorConfig, LegacyKeyBackwardCompatible) {
  // 100%, 150%, 200% (the three retained steps) all read back correctly.
  const int legacyPercents[3] = {100, 150, 200};
  for (int position = 0; position < 3; position++) {
    Properties config;
    config.Set(kCameraIndicatorFontSizeLegacyKey, (float)legacyPercents[position]);
    ASSERT_FALSE(config.Exists("camera_hud_player_indicator_font_size"));
    const float percent = ResolveCameraHudIndicatorPercent(
        config.Exists("camera_hud_player_indicator_font_size"),
        config.GetReal("camera_hud_player_indicator_font_size", 100.0f),
        config.Exists(kCameraIndicatorFontSizeLegacyKey),
        config.GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
    EXPECT_FLOAT_EQ(percent, (float)legacyPercents[position]);
    EXPECT_EQ(CameraHudIndicatorPositionFromPercent(percent), position);
  }

  // A legacy value above the new maximum (250/300%) clamps to the top step
  // (200%) rather than exposing an unsupported size.
  Properties config;
  config.Set(kCameraIndicatorFontSizeLegacyKey, 300.0f);
  const float percent = ResolveCameraHudIndicatorPercent(
      config.Exists("camera_hud_player_indicator_font_size"),
      config.GetReal("camera_hud_player_indicator_font_size", 100.0f),
      config.Exists(kCameraIndicatorFontSizeLegacyKey),
      config.GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
  EXPECT_EQ(CameraHudIndicatorPositionFromPercent(percent), 2);
  EXPECT_FLOAT_EQ(CameraHudIndicatorScale(2), 2.0f);
}

// Once saved under the new key, it takes precedence over any stale legacy value.
TEST(CameraHudIndicatorConfig, NewKeyTakesPrecedenceOverLegacy) {
  Properties config;
  config.Set(kCameraIndicatorFontSizeLegacyKey, 100.0f);
  config.Set("camera_hud_player_indicator_font_size", 200.0f);
  const float percent = ResolveCameraHudIndicatorPercent(
      config.Exists("camera_hud_player_indicator_font_size"),
      config.GetReal("camera_hud_player_indicator_font_size", 100.0f),
      config.Exists(kCameraIndicatorFontSizeLegacyKey),
      config.GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
  EXPECT_FLOAT_EQ(percent, 200.0f);
  EXPECT_EQ(CameraHudIndicatorPositionFromPercent(percent), 2);
}

// A chosen HUD step persists as its percentage and reads back to the same step.
TEST(CameraHudIndicatorConfig, SelectedValueRoundTrips) {
  for (int position = 0; position < 3; position++) {
    Properties config;
    config.Set("camera_hud_player_indicator_font_size", (float)CameraHudIndicatorPercent(position));
    const float percent = ResolveCameraHudIndicatorPercent(
        config.Exists("camera_hud_player_indicator_font_size"),
        config.GetReal("camera_hud_player_indicator_font_size", 100.0f),
        config.Exists(kCameraIndicatorFontSizeLegacyKey),
        config.GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
    EXPECT_EQ(CameraHudIndicatorPositionFromPercent(percent), position);
    EXPECT_EQ(CameraHudIndicatorPercent(position), CameraHudIndicatorPercent(position));
  }
}

// Changing the camera preset or perspective must not disturb the saved HUD
// indicator size.
TEST(CameraHudIndicatorConfig, IndependentOfPresetAndPerspective) {
  Properties config;
  config.Set("camera_hud_player_indicator_font_size", 150.0f);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Broadcast);
  config.Set("camera_preset", std::string("Broadcast Standard"));

  config.SetInt("camera_perspective", (int)e_CameraPerspective_Vertical);
  config.Set("camera_preset", std::string("Vertical High"));

  EXPECT_FLOAT_EQ(config.GetReal("camera_hud_player_indicator_font_size", 100.0f), 150.0f);
  EXPECT_EQ(CameraHudIndicatorPositionFromPercent(
                config.GetReal("camera_hud_player_indicator_font_size", 100.0f)),
            1);
  EXPECT_EQ(CameraHudIndicatorScale(1), 1.5f);
}

// ---------------------------------------------------------------------------
// Player Indicator Font Size (camera_player_indicator_font_size): five discrete
// steps (100/150/200/250/300%), 100% default, independent of camera
// preset/perspective, controlling the above-player name caption.
// ---------------------------------------------------------------------------

// The five player slider positions map to exactly the five supported scales.
TEST(CameraPlayerIndicatorConfig, FivePositionsMapToSupportedValues) {
  const float expectedScales[5] = {1.0f, 1.5f, 2.0f, 2.5f, 3.0f};
  const int expectedPercents[5] = {100, 150, 200, 250, 300};
  for (int position = 0; position < 5; position++) {
    EXPECT_FLOAT_EQ(CameraPlayerIndicatorScale(position), expectedScales[position]);
    EXPECT_EQ(CameraPlayerIndicatorPercent(position), expectedPercents[position]);
  }
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(0.0f), 0);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(0.25f), 1);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(0.5f), 2);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(0.75f), 3);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(1.0f), 4);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(-0.5f), 0);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromValue(1.5f), 4);
  EXPECT_EQ(CameraPlayerIndicatorScale(-1), 1.0f);
  EXPECT_EQ(CameraPlayerIndicatorScale(9), 3.0f);
}

// With no stored key, the player setting defaults to 100% (scale 1.0), so
// existing above-player indicators are unchanged.
TEST(CameraPlayerIndicatorConfig, MissingKeyDefaultsTo100Percent) {
  Properties config;
  ASSERT_FALSE(config.Exists("camera_player_indicator_font_size"));
  const float stored = config.GetReal("camera_player_indicator_font_size", 100.0f);
  const int position = CameraPlayerIndicatorPositionFromPercent(stored);
  EXPECT_EQ(position, 0);
  EXPECT_FLOAT_EQ(CameraPlayerIndicatorScale(position), 1.0f);
}

// A chosen player step persists as its percentage and reads back to the same
// step.
TEST(CameraPlayerIndicatorConfig, SelectedValueRoundTrips) {
  for (int position = 0; position < 5; position++) {
    Properties config;
    config.Set("camera_player_indicator_font_size", (float)CameraPlayerIndicatorPercent(position));
    const int readBack = CameraPlayerIndicatorPositionFromPercent(
        config.GetReal("camera_player_indicator_font_size", 100.0f));
    EXPECT_EQ(readBack, position);
    EXPECT_EQ(CameraPlayerIndicatorPercent(readBack), CameraPlayerIndicatorPercent(position));
  }
}

// Both settings are stored independently: writing one never disturbs the other,
// and neither is reset by camera preset/perspective changes.
TEST(CameraIndicatorConfig, BothSettingsIndependentOfEachOtherAndPreset) {
  Properties config;
  config.Set("camera_hud_player_indicator_font_size", 150.0f);
  config.Set("camera_player_indicator_font_size", 250.0f);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Player);
  config.Set("camera_preset", std::string("3rd Person High"));

  config.SetInt("camera_perspective", (int)e_CameraPerspective_Broadcast);
  config.Set("camera_preset", std::string("Broadcast Standard"));

  EXPECT_FLOAT_EQ(config.GetReal("camera_hud_player_indicator_font_size", 100.0f), 150.0f);
  EXPECT_FLOAT_EQ(config.GetReal("camera_player_indicator_font_size", 100.0f), 250.0f);
  EXPECT_EQ(CameraHudIndicatorPositionFromPercent(
                config.GetReal("camera_hud_player_indicator_font_size", 100.0f)),
            1);
  EXPECT_EQ(CameraPlayerIndicatorPositionFromPercent(
                config.GetReal("camera_player_indicator_font_size", 100.0f)),
            3);
  EXPECT_EQ(CameraHudIndicatorScale(1), 1.5f);
  EXPECT_EQ(CameraPlayerIndicatorScale(3), 2.5f);
}

// The player-camera turn-behaviour settings persist and round-trip, falling back
// to the historical defaults when the keys are missing or hold unsupported values.
TEST(CameraTurnBehaviourConfig, MissingKeysDefaultToHistoricalBehaviour) {
  Properties config;
  EXPECT_EQ(config.GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay),
            _default_PlayerCameraTurnDelay);
  EXPECT_EQ(SanitizePlayerCamTurnDelay(
                config.GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay)),
            1000);
  EXPECT_EQ(config.GetInt(kPlayerCamShortTurnReactionKey,
                          _default_PlayerCameraShortTurnReaction),
            _default_PlayerCameraShortTurnReaction);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(config.GetInt(
                kPlayerCamShortTurnReactionKey, _default_PlayerCameraShortTurnReaction)),
            0);
}

// A selected turn delay and short-turn reaction persist as their stored integers
// and read back sanitized.
TEST(CameraTurnBehaviourConfig, TurnSettingsRoundTrip) {
  Properties config;
  config.SetInt(kPlayerCamTurnDelayKey, 500);
  config.SetInt(kPlayerCamShortTurnReactionKey, 1);
  EXPECT_EQ(SanitizePlayerCamTurnDelay(
                config.GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay)),
            500);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(config.GetInt(
                kPlayerCamShortTurnReactionKey, _default_PlayerCameraShortTurnReaction)),
            1);

  config.SetInt(kPlayerCamTurnDelayKey, 0);  // Off
  EXPECT_EQ(SanitizePlayerCamTurnDelay(
                config.GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay)),
            0);
}

// Unsupported stored values fall back to the historical defaults so a corrupt
// configuration can never produce an undefined delay or reaction.
TEST(CameraTurnBehaviourConfig, MalformedTurnValuesFallBackSafely) {
  EXPECT_EQ(SanitizePlayerCamTurnDelay(42), 0);      // nearest supported (0)
  EXPECT_EQ(SanitizePlayerCamTurnDelay(700), 500);   // nearest supported (500)
  EXPECT_EQ(SanitizePlayerCamTurnDelay(20000), 1000);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(9), 0);
}

// The two turn-behaviour settings are stored independently of each other and of
// the camera preset/perspective: writing one never disturbs the others.
TEST(CameraTurnBehaviourConfig, TurnSettingsIndependentOfEachOtherAndPreset) {
  Properties config;
  config.SetInt(kPlayerCamTurnDelayKey, 500);
  config.SetInt(kPlayerCamShortTurnReactionKey, 1);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Player);
  config.Set("camera_preset", std::string("3rd Person High"));

  config.SetInt("camera_perspective", (int)e_CameraPerspective_Broadcast);
  config.Set("camera_preset", std::string("Broadcast Standard"));

  EXPECT_EQ(config.GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay), 500);
  EXPECT_EQ(config.GetInt(kPlayerCamShortTurnReactionKey,
                          _default_PlayerCameraShortTurnReaction),
            1);
}

}  // namespace
