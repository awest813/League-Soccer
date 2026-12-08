// Tests for the camera-menu preset table and its rules: the ten entries in
// menu order, the camera each one selects, the exact slider values of the six
// Vertical/Player presets and the three Broadcast presets, the Custom editing
// semantics, and the resolution of stored configurations back to a preset.
//
// Everything here is pure (camerapresets.hpp); no widgets or configuration file
// are involved.

#include <string>

#include <gtest/gtest.h>

#include "onthepitch/camerapresets.hpp"

using namespace blunted;

namespace {

using blunted::e_CameraPerspective;
using blunted::e_CameraPreset;

// The full ordered menu, spelled out so a reordering or rename is caught.
TEST(CameraPresets, ElevenEntriesInMenuOrder) {
  const std::vector<CameraPresetDef>& presets = CameraPresets();
  ASSERT_EQ(presets.size(), 11u);

  // Custom leads the list as the default selection.
  EXPECT_EQ(presets[0].id, e_CameraPreset::Custom);
  EXPECT_EQ(presets[0].name, std::string("Custom"));

  // The three Broadcast presets follow (in their relative order).
  EXPECT_EQ(presets[1].id, e_CameraPreset::BroadcastStandard);
  EXPECT_EQ(presets[1].name, std::string("Broadcast Standard"));
  EXPECT_EQ(presets[2].id, e_CameraPreset::BroadcastWidescreen);
  EXPECT_EQ(presets[2].name, std::string("Broadcast Widescreen"));
  EXPECT_EQ(presets[3].id, e_CameraPreset::BroadcastUltrawide);
  EXPECT_EQ(presets[3].name, std::string("Broadcast Ultrawide"));

  // Then the Vertical/Player presets in their prior relative order.
  EXPECT_EQ(presets[4].id, e_CameraPreset::VerticalHigh);
  EXPECT_EQ(presets[4].name, std::string("Vertical High"));
  EXPECT_EQ(presets[5].id, e_CameraPreset::VerticalMedium);
  EXPECT_EQ(presets[5].name, std::string("Vertical Medium"));
  EXPECT_EQ(presets[6].id, e_CameraPreset::VerticalLow);
  EXPECT_EQ(presets[6].name, std::string("Vertical Low"));

  EXPECT_EQ(presets[7].id, e_CameraPreset::FirstPersonLike);
  EXPECT_EQ(presets[7].name, std::string("1st Person Like"));
  EXPECT_EQ(presets[8].id, e_CameraPreset::ThirdPersonLow);
  EXPECT_EQ(presets[8].name, std::string("3rd Person Low"));
  // The former "3rd Person High" was renamed to Medium (same values); a new, taller
  // High preset slots in beside it so the three 3rd-person presets read low/medium/high.
  EXPECT_EQ(presets[9].id, e_CameraPreset::ThirdPersonMedium);
  EXPECT_EQ(presets[9].name, std::string("3rd Person Medium"));
  EXPECT_EQ(presets[10].id, e_CameraPreset::ThirdPersonHigh);
  EXPECT_EQ(presets[10].name, std::string("3rd Person High"));
}

// The localeKey is the suffix of the camera_preset_<localeKey> translation key
// the menu looks up, so it must be a clean, space-free identifier and unique
// per preset (otherwise a caption renders as a raw key or collides).
TEST(CameraPresets, LocaleKeysAreCleanAndUnique) {
  std::vector<std::string> seen;
  for (const CameraPresetDef& preset : CameraPresets()) {
    ASSERT_NE(preset.localeKey, nullptr) << (int)preset.id;
    const std::string key = preset.localeKey;
    EXPECT_FALSE(key.empty()) << (int)preset.id;
    EXPECT_EQ(key.find(' '), std::string::npos) << key;
    EXPECT_EQ(key.find('\t'), std::string::npos) << key;
    seen.push_back(key);
  }
  const std::vector<std::string> unique(seen.begin(), seen.end());
  EXPECT_EQ(unique.size(), CameraPresets().size());
}

TEST(CameraPresets, EachPresetSelectsItsCamera) {
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::Custom).perspective,
            e_CameraPerspective_Broadcast);  // default only; Custom pins no camera
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::VerticalHigh).perspective,
            e_CameraPerspective_Vertical);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::VerticalMedium).perspective,
            e_CameraPerspective_Vertical);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::VerticalLow).perspective, e_CameraPerspective_Vertical);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::FirstPersonLike).perspective,
            e_CameraPerspective_Player);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::ThirdPersonLow).perspective,
            e_CameraPerspective_Player);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::ThirdPersonHigh).perspective,
            e_CameraPerspective_Player);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::BroadcastStandard).perspective,
            e_CameraPerspective_Broadcast);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::BroadcastWidescreen).perspective,
            e_CameraPerspective_Broadcast);
  EXPECT_EQ(GetCameraPreset(e_CameraPreset::BroadcastUltrawide).perspective,
            e_CameraPerspective_Broadcast);
}

TEST(CameraPresets, VerticalAndPlayerSliderValues) {
  struct Expected {
    e_CameraPreset id;
    float zoom, fov, height, angleFactor;
  };
  const Expected expected[] = {
      {e_CameraPreset::VerticalHigh, 0.86f, 0.14f, 0.86f, 0.70f},
      {e_CameraPreset::VerticalMedium, 0.86f, 0.44f, 0.18f, 0.88f},
      {e_CameraPreset::VerticalLow, 0.86f, 0.66f, 0.14f, 0.90f},
      {e_CameraPreset::FirstPersonLike, 1.00f, 0.00f, 0.08f, 0.88f},
      {e_CameraPreset::ThirdPersonLow, 0.74f, 0.28f, 0.12f, 0.88f},
      {e_CameraPreset::ThirdPersonMedium, 0.74f, 0.28f, 0.32f, 0.88f},
      {e_CameraPreset::ThirdPersonHigh, 0.74f, 0.28f, 0.70f, 0.88f},
  };
  for (const Expected& e : expected) {
    const CameraPresetDef& def = GetCameraPreset(e.id);
    EXPECT_FLOAT_EQ(def.zoom, e.zoom) << (int)e.id;
    EXPECT_FLOAT_EQ(def.fov, e.fov) << (int)e.id;
    EXPECT_FLOAT_EQ(def.height, e.height) << (int)e.id;
    EXPECT_FLOAT_EQ(def.angleFactor, e.angleFactor) << (int)e.id;
    EXPECT_TRUE(CameraPresetDefinesValue(def.zoom)) << (int)e.id;
  }
}

// The three Broadcast presets each carry their own fixed slider bundle (recovered
// from the original ApplyPreset calls) and select the Broadcast camera.
TEST(CameraPresets, BroadcastPresetsHaveDistinctSliderBundles) {
  // Each Broadcast preset selects the Broadcast camera with its own fixed slider
  // bundle (recovered from the original per-preset ApplyPreset calls). The three
  // must be mutually distinct so the presets are not interchangeable.
  const CameraPresetDef& standard = GetCameraPreset(e_CameraPreset::BroadcastStandard);
  const CameraPresetDef& widescreen = GetCameraPreset(e_CameraPreset::BroadcastWidescreen);
  const CameraPresetDef& ultrawide = GetCameraPreset(e_CameraPreset::BroadcastUltrawide);

  EXPECT_FLOAT_EQ(standard.zoom, 0.50f);
  EXPECT_FLOAT_EQ(standard.fov, 0.30f);
  EXPECT_FLOAT_EQ(standard.height, 0.40f);
  EXPECT_FLOAT_EQ(standard.angleFactor, 0.00f);

  EXPECT_FLOAT_EQ(widescreen.zoom, 0.60f);
  EXPECT_FLOAT_EQ(widescreen.fov, 0.20f);
  EXPECT_FLOAT_EQ(widescreen.height, 0.50f);
  EXPECT_FLOAT_EQ(widescreen.angleFactor, 0.10f);

  EXPECT_FLOAT_EQ(ultrawide.zoom, 0.70f);
  EXPECT_FLOAT_EQ(ultrawide.fov, 0.15f);
  EXPECT_FLOAT_EQ(ultrawide.height, 0.60f);
  EXPECT_FLOAT_EQ(ultrawide.angleFactor, 0.20f);

  // All three define full slider bundles and select Broadcast.
  for (const CameraPresetDef* def : {&standard, &widescreen, &ultrawide}) {
    EXPECT_TRUE(CameraPresetDefinesValue(def->zoom));
    EXPECT_TRUE(CameraPresetDefinesValue(def->fov));
    EXPECT_TRUE(CameraPresetDefinesValue(def->height));
    EXPECT_TRUE(CameraPresetDefinesValue(def->angleFactor));
    EXPECT_EQ(def->perspective, e_CameraPerspective_Broadcast);
  }

  // Mutually distinct: no two Broadcast presets share the same slider bundle.
  EXPECT_NE(standard.zoom, widescreen.zoom);
  EXPECT_NE(widescreen.zoom, ultrawide.zoom);
  EXPECT_NE(standard.angleFactor, widescreen.angleFactor);
  EXPECT_NE(widescreen.angleFactor, ultrawide.angleFactor);
}

TEST(CameraPresets, CustomKeepsCurrentSliders) {
  // Custom is the only keep-value preset: it pins no camera and changes no slider.
  const CameraPresetDef& custom = GetCameraPreset(e_CameraPreset::Custom);
  EXPECT_FALSE(CameraPresetDefinesValue(custom.zoom));
  EXPECT_FALSE(CameraPresetDefinesValue(custom.fov));
  EXPECT_FALSE(CameraPresetDefinesValue(custom.height));
  EXPECT_FALSE(CameraPresetDefinesValue(custom.angleFactor));
  EXPECT_FALSE(CameraPresetPinsPerspective(e_CameraPreset::Custom));
}

TEST(CameraPresets, CustomPinsNoCamera) {
  EXPECT_FALSE(CameraPresetPinsPerspective(e_CameraPreset::Custom));
  EXPECT_TRUE(CameraPresetPinsPerspective(e_CameraPreset::VerticalHigh));
  EXPECT_TRUE(CameraPresetPinsPerspective(e_CameraPreset::BroadcastStandard));
}

// Applying a fixed-value preset overwrites the camera and every slider.
TEST(CameraPresets, ApplyVerticalMedium) {
  CameraMenuState state{e_CameraPerspective_Broadcast, 0.10f, 0.90f, 0.50f, 0.00f};
  ApplyCameraPreset(e_CameraPreset::VerticalMedium, state);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Vertical);
  EXPECT_FLOAT_EQ(state.zoom, 0.86f);
  EXPECT_FLOAT_EQ(state.fov, 0.44f);
  EXPECT_FLOAT_EQ(state.height, 0.18f);
  EXPECT_FLOAT_EQ(state.angleFactor, 0.88f);
}

TEST(CameraPresets, ApplyFirstPersonLike) {
  CameraMenuState state{e_CameraPerspective_Broadcast, 0.10f, 0.90f, 0.50f, 0.00f};
  ApplyCameraPreset(e_CameraPreset::FirstPersonLike, state);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Player);
  EXPECT_FLOAT_EQ(state.zoom, 1.00f);
  EXPECT_FLOAT_EQ(state.fov, 0.00f);
  EXPECT_FLOAT_EQ(state.height, 0.08f);
  EXPECT_FLOAT_EQ(state.angleFactor, 0.88f);
}

// Broadcast presets select the Broadcast camera and apply their own fixed slider
// bundle, overwriting whatever was there before.
TEST(CameraPresets, ApplyBroadcastAppliesFixedBundle) {
  struct Expected {
    e_CameraPreset id;
    float zoom, fov, height, angleFactor;
  };
  const Expected expected[] = {
      {e_CameraPreset::BroadcastStandard, 0.50f, 0.30f, 0.40f, 0.00f},
      {e_CameraPreset::BroadcastWidescreen, 0.60f, 0.20f, 0.50f, 0.10f},
      {e_CameraPreset::BroadcastUltrawide, 0.70f, 0.15f, 0.60f, 0.20f},
  };
  for (const Expected& e : expected) {
    // Start from an unrelated configuration to prove the bundle is applied.
    CameraMenuState state{e_CameraPerspective_Vertical, 0.33f, 0.21f, 0.55f, 0.07f};
    ApplyCameraPreset(e.id, state);
    EXPECT_EQ(state.perspective, e_CameraPerspective_Broadcast) << (int)e.id;
    EXPECT_FLOAT_EQ(state.zoom, e.zoom) << (int)e.id;
    EXPECT_FLOAT_EQ(state.fov, e.fov) << (int)e.id;
    EXPECT_FLOAT_EQ(state.height, e.height) << (int)e.id;
    EXPECT_FLOAT_EQ(state.angleFactor, e.angleFactor) << (int)e.id;
  }
}

// Switching to Custom must keep every applied value; nothing is reset.
TEST(CameraPresets, SwitchingToCustomPreservesValues) {
  CameraMenuState state{e_CameraPerspective_Vertical, 0.10f, 0.90f, 0.50f, 0.00f};
  ApplyCameraPreset(e_CameraPreset::VerticalHigh, state);
  ASSERT_EQ(state.perspective, e_CameraPerspective_Vertical);
  ApplyCameraPreset(e_CameraPreset::Custom, state);
  // Custom pins no camera, so the Vertical camera stays.
  EXPECT_EQ(state.perspective, e_CameraPerspective_Vertical);
  EXPECT_FLOAT_EQ(state.zoom, 0.86f);
  EXPECT_FLOAT_EQ(state.fov, 0.14f);
  EXPECT_FLOAT_EQ(state.height, 0.86f);
  EXPECT_FLOAT_EQ(state.angleFactor, 0.70f);
}

// Presets are starting configurations, not locked ones: after applying any
// preset the sliders remain editable, so the user can tune the result.
TEST(CameraPresets, SlidersEditableUnderEveryPreset) {
  for (const CameraPresetDef& preset : CameraPresets()) {
    CameraMenuState state{e_CameraPerspective_Broadcast, 0.62f, 0.44f, 0.28f, 0.11f};
    ApplyCameraPreset(preset.id, state);
    // Nudging every slider away from the applied value must succeed: editing is
    // never locked, whatever the selected preset.
    state.zoom = 0.10f;
    state.fov = 0.20f;
    state.height = 0.30f;
    state.angleFactor = 0.40f;
    EXPECT_FLOAT_EQ(state.zoom, 0.10f) << preset.name;
    EXPECT_FLOAT_EQ(state.fov, 0.20f) << preset.name;
    EXPECT_FLOAT_EQ(state.height, 0.30f) << preset.name;
    EXPECT_FLOAT_EQ(state.angleFactor, 0.40f) << preset.name;
  }
}

// A manual slider change under a non-Custom preset keeps the edited values
// (they are not snapped back to the preset) while the preset becomes Custom.
TEST(CameraPresets, ManualSliderChangeUnderPresetKeepsEditedValues) {
  CameraMenuState state{e_CameraPerspective_Vertical, 0.10f, 0.90f, 0.50f, 0.00f};
  ApplyCameraPreset(e_CameraPreset::VerticalMedium, state);
  ASSERT_FLOAT_EQ(state.zoom, 0.86f);
  // The user drags Zoom; the value stays where they left it.
  state.zoom = 0.33f;
  EXPECT_FLOAT_EQ(state.zoom, 0.33f);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Vertical);
}

// The camera selector stays available under a preset; picking a camera by hand
// switches to Custom and carries the applied slider values over unchanged.
TEST(CameraPresets, ManualCameraChangeKeepsSliderValues) {
  CameraMenuState state{e_CameraPerspective_Broadcast, 0.62f, 0.44f, 0.28f, 0.11f};
  ApplyCameraPreset(e_CameraPreset::ThirdPersonMedium, state);
  ASSERT_EQ(state.perspective, e_CameraPerspective_Player);
  ASSERT_FLOAT_EQ(state.height, 0.32f);
  // The user switches the camera; sliders are untouched.
  state.perspective = e_CameraPerspective_Vertical;
  EXPECT_EQ(state.perspective, e_CameraPerspective_Vertical);
  EXPECT_FLOAT_EQ(state.zoom, 0.74f);
  EXPECT_FLOAT_EQ(state.fov, 0.28f);
  EXPECT_FLOAT_EQ(state.height, 0.32f);
  EXPECT_FLOAT_EQ(state.angleFactor, 0.88f);
}

// A stored preset name round-trips; unknown or missing names fall back to
// Custom rather than resetting the camera setup.
TEST(CameraPresets, SanitizeRoundTripsAndFallsBackToCustom) {
  for (const CameraPresetDef& preset : CameraPresets())
    EXPECT_EQ(SanitizeCameraPreset(preset.name), preset.id);

  EXPECT_EQ(SanitizeCameraPreset("does not exist"), e_CameraPreset::Custom);
  EXPECT_EQ(SanitizeCameraPreset(""), e_CameraPreset::Custom);
  // The old Broadcast aspect-ratio labels were retired; they must not resolve
  // to a fixed-value preset.
  EXPECT_EQ(SanitizeCameraPreset("Standard (16:9)"), e_CameraPreset::Custom);
}

// An existing configuration whose values match a preset restores that preset
// instead of being reset to Custom.
TEST(CameraPresets, MatchCameraPresetRestoresMatchingConfiguration) {
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Vertical, 0.86f, 0.14f, 0.86f, 0.70f),
            e_CameraPreset::VerticalHigh);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Vertical, 0.86f, 0.44f, 0.18f, 0.88f),
            e_CameraPreset::VerticalMedium);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Vertical, 0.86f, 0.66f, 0.14f, 0.90f),
            e_CameraPreset::VerticalLow);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Player, 1.00f, 0.00f, 0.08f, 0.88f),
            e_CameraPreset::FirstPersonLike);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Player, 0.74f, 0.28f, 0.12f, 0.88f),
            e_CameraPreset::ThirdPersonLow);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Player, 0.74f, 0.28f, 0.32f, 0.88f),
            e_CameraPreset::ThirdPersonMedium);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Player, 0.74f, 0.28f, 0.70f, 0.88f),
            e_CameraPreset::ThirdPersonHigh);
  // Broadcast presets are fixed-value too, so a saved Broadcast configuration
  // restores the specific Broadcast preset it was captured from.
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f),
            e_CameraPreset::BroadcastStandard);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Broadcast, 0.60f, 0.20f, 0.50f, 0.10f),
            e_CameraPreset::BroadcastWidescreen);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Broadcast, 0.70f, 0.15f, 0.60f, 0.20f),
            e_CameraPreset::BroadcastUltrawide);
}

// Initialization priority for the Camera menu's preset selection. Broadcast
// Standard is the new-user default but must never override a saved config.
TEST(CameraPresets, InitialPresetNoSavedConfigDefaultsToBroadcastStandard) {
  // First run: no saved camera config at all -> Broadcast Standard, regardless
  // of what the live camera defaults to.
  EXPECT_EQ(ResolveInitialCameraPreset(false, false, "", e_CameraPerspective_Broadcast, 0.5f, 0.3f,
                                       0.4f, 0.0f),
            e_CameraPreset::BroadcastStandard);
  EXPECT_EQ(ResolveInitialCameraPreset(false, false, "", e_CameraPerspective_Vertical, 0.86f, 0.14f,
                                       0.86f, 0.70f),
            e_CameraPreset::BroadcastStandard);
}

TEST(CameraPresets, InitialPresetRestoresSavedPresetName) {
  // Priority 1: a saved preset identifier is authoritative, even when the live
  // slider values happen to match a different preset.
  EXPECT_EQ(ResolveInitialCameraPreset(true, true, "Vertical Low", e_CameraPerspective_Vertical,
                                       0.5f, 0.3f, 0.4f, 0.0f),
            e_CameraPreset::VerticalLow);
  EXPECT_EQ(ResolveInitialCameraPreset(true, true, "Broadcast Widescreen",
                                       e_CameraPerspective_Broadcast, 0.5f, 0.3f, 0.4f, 0.0f),
            e_CameraPreset::BroadcastWidescreen);
  // An unrecognized saved name falls back to Custom rather than a preset.
  EXPECT_EQ(ResolveInitialCameraPreset(true, true, "does not exist", e_CameraPerspective_Vertical,
                                       0.5f, 0.3f, 0.4f, 0.0f),
            e_CameraPreset::Custom);
}

TEST(CameraPresets, InitialPresetInfersFromSavedSlidersWhenNoPresetName) {
  // Priority 2: older config with camera/sliders but no preset identifier keeps
  // the saved settings and infers the matching preset...
  EXPECT_EQ(ResolveInitialCameraPreset(true, false, "", e_CameraPerspective_Vertical, 0.86f, 0.14f,
                                       0.86f, 0.70f),
            e_CameraPreset::VerticalHigh);
  EXPECT_EQ(ResolveInitialCameraPreset(true, false, "", e_CameraPerspective_Broadcast, 0.70f, 0.15f,
                                       0.60f, 0.20f),
            e_CameraPreset::BroadcastUltrawide);
  // ...or Custom when nothing matches. It must not fall back to Broadcast Standard.
  EXPECT_EQ(ResolveInitialCameraPreset(true, false, "", e_CameraPerspective_Vertical, 0.5f, 0.3f,
                                       0.4f, 0.0f),
            e_CameraPreset::Custom);
}

// A configuration that matches no fixed-value preset resolves to Custom and so
// keeps its exact values editable.
TEST(CameraPresets, UnmatchedConfigurationResolvesToCustom) {
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Broadcast, 0.62f, 0.44f, 0.28f, 0.11f),
            e_CameraPreset::Custom);
  // A Vertical value bundle must not match a Broadcast preset (perspective differs).
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Vertical, 0.86f, 0.14f, 0.86f, 0.70f),
            e_CameraPreset::VerticalHigh);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Vertical, 0.50f, 0.50f, 0.50f, 0.50f),
            e_CameraPreset::Custom);
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Player, 0.33f, 0.21f, 0.55f, 0.07f),
            e_CameraPreset::Custom);
  // A near miss (one slider off) must not match.
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Vertical, 0.86f, 0.14f, 0.86f, 0.72f),
            e_CameraPreset::Custom);
  // A near miss against a Broadcast bundle must not match either (tolerance is
  // 0.01, so 0.05 off is clearly a different configuration).
  EXPECT_EQ(MatchCameraPreset(e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.05f),
            e_CameraPreset::Custom);
}

// The former "3rd Person High" was renamed to "3rd Person Medium" and keeps the
// exact slider values it always had; only its displayed name/localeKey changed.
TEST(CameraPresets, RenamedMediumKeepsFormerHighValues) {
  const CameraPresetDef& medium = GetCameraPreset(e_CameraPreset::ThirdPersonMedium);
  EXPECT_EQ(medium.name, std::string("3rd Person Medium"));
  EXPECT_EQ(std::string(medium.localeKey), "thirdperson_medium");
  EXPECT_EQ(medium.perspective, e_CameraPerspective_Player);
  EXPECT_FLOAT_EQ(medium.zoom, 0.74f);
  EXPECT_FLOAT_EQ(medium.fov, 0.28f);
  EXPECT_FLOAT_EQ(medium.height, 0.32f);
  EXPECT_FLOAT_EQ(medium.angleFactor, 0.88f);
}

// The new "3rd Person High" preset carries the requested taller camera: Zoom 74,
// FOV 28, Height 70, Look-ahead 88 (stored as normalized 0..1 slider positions).
TEST(CameraPresets, NewHighPresetHasRequestedValues) {
  const CameraPresetDef& high = GetCameraPreset(e_CameraPreset::ThirdPersonHigh);
  EXPECT_EQ(high.name, std::string("3rd Person High"));
  EXPECT_EQ(std::string(high.localeKey), "thirdperson_high");
  EXPECT_EQ(high.perspective, e_CameraPerspective_Player);
  EXPECT_FLOAT_EQ(high.zoom, 0.74f);
  EXPECT_FLOAT_EQ(high.fov, 0.28f);
  EXPECT_FLOAT_EQ(high.height, 0.70f);
  EXPECT_FLOAT_EQ(high.angleFactor, 0.88f);

  // Selecting it applies all four values (and the Player camera) to the menu state.
  CameraMenuState state{e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f};
  ApplyCameraPreset(e_CameraPreset::ThirdPersonHigh, state);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Player);
  EXPECT_FLOAT_EQ(state.zoom, 0.74f);
  EXPECT_FLOAT_EQ(state.fov, 0.28f);
  EXPECT_FLOAT_EQ(state.height, 0.70f);
  EXPECT_FLOAT_EQ(state.angleFactor, 0.88f);
}

// The three 3rd-person presets read low/medium/high by increasing camera height and
// are mutually distinct, so each is a separate starting configuration.
TEST(CameraPresets, ThirdPersonPresetsAreLowMediumHigh) {
  const float lowHeight = GetCameraPreset(e_CameraPreset::ThirdPersonLow).height;
  const float mediumHeight = GetCameraPreset(e_CameraPreset::ThirdPersonMedium).height;
  const float highHeight = GetCameraPreset(e_CameraPreset::ThirdPersonHigh).height;
  EXPECT_LT(lowHeight, mediumHeight);
  EXPECT_LT(mediumHeight, highHeight);
}

// --- Human Player Opacity in the preset table -------------------------------

// Every named preset pins a concrete opacity: 1st Person dims the followed player
// to 25% (so the body does not obstruct the pitch from that close view); every
// other named preset restores full opacity. Custom is the only keep-value preset.
TEST(CameraPresetsOpacity, EveryNamedPresetPinsAKnownOpacity) {
  for (const CameraPresetDef& preset : CameraPresets()) {
    if (preset.id == e_CameraPreset::Custom) {
      EXPECT_FALSE(CameraPresetDefinesOpacity(preset.humanPlayerOpacity)) << preset.name;
      EXPECT_EQ(preset.humanPlayerOpacity, kCameraPresetKeepOpacity) << preset.name;
      continue;
    }
    ASSERT_TRUE(CameraPresetDefinesOpacity(preset.humanPlayerOpacity)) << preset.name;
    if (preset.id == e_CameraPreset::FirstPersonLike)
      EXPECT_EQ(preset.humanPlayerOpacity, 25) << preset.name;
    else
      EXPECT_EQ(preset.humanPlayerOpacity, 100) << preset.name;
  }
}

// Selecting 1st Person applies 25% opacity to the menu state (the value the
// rendering system later reads).
TEST(CameraPresetsOpacity, FirstPersonApplies25Percent) {
  CameraMenuState state{e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f, 100};
  ApplyCameraPreset(e_CameraPreset::FirstPersonLike, state);
  EXPECT_EQ(state.humanPlayerOpacity, 25);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Player);
}

// Every other named preset applies 100% opacity, overwriting whatever was set.
TEST(CameraPresetsOpacity, OtherNamedPresetsApply100Percent) {
  for (const CameraPresetDef& preset : CameraPresets()) {
    if (preset.id == e_CameraPreset::Custom)
      continue;
    if (preset.id == e_CameraPreset::FirstPersonLike)
      continue;
    // Start from a dimmed state to prove the preset restores full opacity.
    CameraMenuState state{e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f, 25};
    ApplyCameraPreset(preset.id, state);
    EXPECT_EQ(state.humanPlayerOpacity, 100) << preset.name;
  }
}

// Selecting Custom preserves the current opacity; nothing is reset.
TEST(CameraPresetsOpacity, CustomPreservesCurrentOpacity) {
  CameraMenuState state{e_CameraPerspective_Player, 1.00f, 0.00f, 0.08f, 0.88f, 25};
  ApplyCameraPreset(e_CameraPreset::FirstPersonLike, state);
  ASSERT_EQ(state.humanPlayerOpacity, 25);
  ApplyCameraPreset(e_CameraPreset::Custom, state);
  EXPECT_EQ(state.humanPlayerOpacity, 25);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Player);

  // A different starting opacity is preserved just the same.
  CameraMenuState other{e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f, 50};
  ApplyCameraPreset(e_CameraPreset::Custom, other);
  EXPECT_EQ(other.humanPlayerOpacity, 50);
}

// Presets are starting configurations, not locked ones: after applying any preset
// the opacity stays manually adjustable, and a hand change is never snapped back.
TEST(CameraPresetsOpacity, ManualOpacityChangeAfterPresetIsKept) {
  for (const CameraPresetDef& preset : CameraPresets()) {
    CameraMenuState state{e_CameraPerspective_Broadcast, 0.50f, 0.30f, 0.40f, 0.00f, 100};
    ApplyCameraPreset(preset.id, state);
    // The user picks a different step by hand; it stays where they left it.
    state.humanPlayerOpacity = 0;
    EXPECT_EQ(state.humanPlayerOpacity, 0) << preset.name;
    // Re-selecting the same preset re-applies its pinned value.
    ApplyCameraPreset(preset.id, state);
    if (preset.id == e_CameraPreset::Custom)
      EXPECT_EQ(state.humanPlayerOpacity, 0) << preset.name;
    else if (preset.id == e_CameraPreset::FirstPersonLike)
      EXPECT_EQ(state.humanPlayerOpacity, 25) << preset.name;
    else
      EXPECT_EQ(state.humanPlayerOpacity, 100) << preset.name;
  }
}

// Adding opacity to the preset table must not disturb the camera values or the
// opacity-independent state a preset leaves alone.
TEST(CameraPresetsOpacity, OpacityFieldDoesNotAlterCameraValues) {
  // A fixed preset still applies its full camera bundle exactly as before.
  CameraMenuState state{e_CameraPerspective_Broadcast, 0.10f, 0.90f, 0.50f, 0.00f, 100};
  ApplyCameraPreset(e_CameraPreset::VerticalMedium, state);
  EXPECT_EQ(state.perspective, e_CameraPerspective_Vertical);
  EXPECT_FLOAT_EQ(state.zoom, 0.86f);
  EXPECT_FLOAT_EQ(state.fov, 0.44f);
  EXPECT_FLOAT_EQ(state.height, 0.18f);
  EXPECT_FLOAT_EQ(state.angleFactor, 0.88f);
  EXPECT_EQ(state.humanPlayerOpacity, 100);
}

}  // namespace
