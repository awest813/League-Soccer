// Tests for the settings-persistence invariant that keeps in-flight edits from
// being lost when the user leaves a Settings sub-page.
//
// The Settings menu saves through a single centralized lifecycle boundary: every
// page's edits are written to the shared in-memory Configuration (a
// blunted::Properties) and flushed to football.config by Properties::SaveFile,
// which is invoked from the page's Exit()/OnClose. Gui2Page::GoBack() (used by
// BOTH the Back button and the ESCAPE key) and Gui2Page::CreatePage() (navigate
// to another page) both call Exit() before the page is destroyed, and the
// window-manager teardown calls Exit() too -- so every normal exit path flushes
// the save. The GUI wiring itself needs a live window manager and cannot run
// headless; what CAN be verified headless is the load-bearing invariant that makes
// that centralized save sufficient: SaveFile persists the ENTIRE in-memory config
// (every key, including one set after load), and the written file round-trips back
// through LoadFile. Because CameraPage/GameplayPage/AudioPage Set() their sliders
// into this shared config and then SaveFile() the whole thing on exit, an in-flight
// edit can never be silently dropped by the save itself.

#include <gtest/gtest.h>

#include <cstdio>
#include <string>

#include "base/properties.hpp"

using blunted::Properties;

namespace {

// A scratch filename in the working directory (the test's cwd is the repo root,
// matching gtest_discover_tests). Removed after each test so nothing is left
// behind and no tracked/untracked repo file is touched.
class TempConfigFile {
 public:
  TempConfigFile() : path("tmp_settings_persistence_roundtrip.config") {}
  ~TempConfigFile() { std::remove(path.c_str()); }

  const std::string& Path() const { return path; }

 private:
  std::string path;
};

}  // namespace

// SaveFile must write EVERY in-memory key, not a subset: a value Set() after
// construction (the "in-flight edit" a slider produces) is included in the write.
TEST(SettingsPersistence, SaveFilePersistsInFlightEdit) {
  TempConfigFile file;
  Properties config;

  // A pre-existing key (as if loaded from football.config at startup)...
  config.Set("camera_preset", std::string("Broadcast Standard"));
  // ...and an in-flight edit made afterward (as a slider change would).
  config.Set("camera_zoom", "0.740000");

  config.SaveFile(file.Path());

  // Reload from disk and confirm BOTH keys survived the round-trip.
  Properties reloaded;
  reloaded.LoadFile(file.Path());
  EXPECT_EQ(reloaded.Get("camera_preset"), std::string("Broadcast Standard"));
  EXPECT_EQ(reloaded.Get("camera_zoom"), std::string("0.740000"));
}

// The save must not drop unrelated keys that were already present: writing one
// page's settings preserves every other key in the shared config (so leaving the
// Camera page never clobbers, say, the gameplay or audio keys).
TEST(SettingsPersistence, SaveFilePreservesUnrelatedKeys) {
  TempConfigFile file;
  Properties config;

  config.Set("gameplay_agilityfactor", "1.000000");
  config.Set("audio_volume", "0.800000");
  // A later "page" edits only its own key...
  config.Set("camera_height", "0.280000");

  config.SaveFile(file.Path());

  Properties reloaded;
  reloaded.LoadFile(file.Path());
  // ...and the unrelated keys are still intact alongside the new one.
  EXPECT_EQ(reloaded.Get("gameplay_agilityfactor"), std::string("1.000000"));
  EXPECT_EQ(reloaded.Get("audio_volume"), std::string("0.800000"));
  EXPECT_EQ(reloaded.Get("camera_height"), std::string("0.280000"));
}

// Two successive saves (e.g. edit -> exit/save, then reopen -> edit -> exit/save)
// round-trip the latest value each time: the second save overwrites cleanly rather
// than accumulating stale entries.
TEST(SettingsPersistence, RepeatedSaveRoundTripsLatestValue) {
  TempConfigFile file;

  Properties first;
  first.Set("camera_zoom", "0.740000");
  first.SaveFile(file.Path());

  Properties second;
  second.Set("camera_zoom", "0.900000");
  second.SaveFile(file.Path());

  Properties reloaded;
  reloaded.LoadFile(file.Path());
  EXPECT_EQ(reloaded.Get("camera_zoom"), std::string("0.900000"));
}

// A value Set() into the config is immediately visible to a subsequent Get() on the
// SAME object (no separate commit step) -- this is what lets a page's Exit() flush
// the slider's latest value without any extra bookkeeping.
TEST(SettingsPersistence, SetValueVisibleBeforeSave) {
  Properties config;
  config.Set("camera_anglefactor", "0.500000");
  EXPECT_EQ(config.Get("camera_anglefactor"), std::string("0.500000"));
}
