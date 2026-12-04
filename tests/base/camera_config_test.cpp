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
#include "onthepitch/camerapresets.hpp"
#include "onthepitch/cameraperspective.hpp"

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
  EXPECT_EQ(SanitizeCameraPerspective(config.GetInt("camera_perspective",
                                                    _default_CameraPerspective)),
            e_CameraPerspective_Vertical);
}

// Malformed (non-numeric) and out-of-range stored values must not crash or
// select an undefined mode; they fall back to Broadcast.
TEST(CameraPerspectiveConfig, MalformedValuesFallBackSafely) {
  Properties garbage;
  garbage.Set("camera_perspective", "not_a_number");
  EXPECT_EQ(SanitizeCameraPerspective(garbage.GetInt("camera_perspective",
                                                     _default_CameraPerspective)),
            e_CameraPerspective_Broadcast);

  Properties outOfRange;
  outOfRange.SetInt("camera_perspective", 42);
  EXPECT_EQ(SanitizeCameraPerspective(outOfRange.GetInt("camera_perspective",
                                                        _default_CameraPerspective)),
            e_CameraPerspective_Broadcast);

  Properties negative;
  negative.SetInt("camera_perspective", -7);
  EXPECT_EQ(SanitizeCameraPerspective(negative.GetInt("camera_perspective",
                                                      _default_CameraPerspective)),
            e_CameraPerspective_Broadcast);
}

// A selected Player mode persists as 2 and reads back as Player.
TEST(CameraPerspectiveConfig, PlayerRoundTrips) {
  Properties config;
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Player);
  ASSERT_TRUE(config.Exists("camera_perspective"));
  EXPECT_EQ(config.GetInt("camera_perspective", _default_CameraPerspective),
            (int)e_CameraPerspective_Player);
  EXPECT_EQ(SanitizeCameraPerspective(config.GetInt("camera_perspective",
                                                    _default_CameraPerspective)),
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
  EXPECT_EQ(SanitizeCameraPerspective(config.GetInt("camera_perspective",
                                                    _default_CameraPerspective)),
            e_CameraPerspective_Vertical);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Player);
  EXPECT_EQ(SanitizeCameraPerspective(config.GetInt("camera_perspective",
                                                    _default_CameraPerspective)),
            e_CameraPerspective_Player);
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Broadcast);
  EXPECT_EQ(SanitizeCameraPerspective(config.GetInt("camera_perspective",
                                                    _default_CameraPerspective)),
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

}  // namespace
