// Tests for the human-player opacity setting: the discrete percentage maps to
// the right render alpha, corrupt/missing configuration falls back to fully
// opaque, and the fade is restricted to the single human-controlled player the
// Player camera follows (everyone else, and every other perspective, stays fully
// opaque).
//
// Exercises the same pure helpers the production code path
// (Match::UpdateHumanPlayerOpacity) calls: SanitizeHumanPlayerOpacity turns a
// stored integer into a valid percentage, and ResolveHumanPlayerOpacityAlpha
// turns (perspective, is-followed-target, percent) into the render alpha.

#include <gtest/gtest.h>

#include "onthepitch/cameraperspective.hpp"

using namespace blunted;

namespace {

using blunted::e_CameraPerspective_Broadcast;
using blunted::e_CameraPerspective_Player;
using blunted::e_CameraPerspective_Vertical;
using blunted::ResolveHumanPlayerOpacityAlpha;
using blunted::SanitizeHumanPlayerOpacity;

// --- percentage sanitization ------------------------------------------------

// A missing key reads as the default (100%), so the feature is inert unless the
// user opts in.
TEST(HumanPlayerOpacity, DefaultIs100Percent) {
  EXPECT_EQ(_default_HumanPlayerOpacity, 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(_default_HumanPlayerOpacity), 100);
}

// All five valid pulldown values are accepted unchanged.
TEST(HumanPlayerOpacity, AllFiveValuesAreValid) {
  EXPECT_EQ(SanitizeHumanPlayerOpacity(0), 0);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(25), 25);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(50), 50);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(75), 75);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(100), 100);
}

// Invalid stored values (corrupt, out of range, stale continuous values) fall
// back to 100% rather than making the player vanish or half-fade unexpectedly.
TEST(HumanPlayerOpacity, InvalidValuesFallBackTo100) {
  EXPECT_EQ(SanitizeHumanPlayerOpacity(-1), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(1), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(24), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(26), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(49), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(51), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(99), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(101), 100);
  EXPECT_EQ(SanitizeHumanPlayerOpacity(1000), 100);
}

// --- alpha mapping ----------------------------------------------------------

// Each valid percentage maps to the matching alpha in [0,1] for the followed
// player under the Player camera.
TEST(HumanPlayerOpacityAlpha, FiveValuesMapToCorrectAlpha) {
  const bool followed = true;
  EXPECT_FLOAT_EQ(
      ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, followed, 0), 0.0f);
  EXPECT_FLOAT_EQ(
      ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, followed, 25), 0.25f);
  EXPECT_FLOAT_EQ(
      ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, followed, 50), 0.5f);
  EXPECT_FLOAT_EQ(
      ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, followed, 75), 0.75f);
  EXPECT_FLOAT_EQ(
      ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, followed, 100), 1.0f);
}

// 100% (the default) yields exactly 1, which keeps the opaque deferred render
// path -- so the default reproduces the pre-feature appearance.
TEST(HumanPlayerOpacityAlpha, FullOpacityUsesOpaquePath) {
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, true, 100), 1.0f);
}

// 0% makes the followed player's body completely invisible.
TEST(HumanPlayerOpacityAlpha, ZeroIsFullyTransparent) {
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, true, 0), 0.0f);
}

// An invalid stored percentage is sanitized before mapping, so it can never
// produce a surprise alpha; it behaves as fully opaque.
TEST(HumanPlayerOpacityAlpha, InvalidPercentFallsBackToOpaque) {
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, true, 42), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, true, -5), 1.0f);
}

// --- perspective / target gating -------------------------------------------

// Only the followed player under the Player camera is faded. Broadcast and
// Vertical keep the followed player fully opaque.
TEST(HumanPlayerOpacityAlpha, NonPlayerPerspectivesStayOpaque) {
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Broadcast, true, 0), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Broadcast, true, 50), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Vertical, true, 0), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Vertical, true, 50), 1.0f);
}

// CPU-controlled players and unrelated human players are never the camera target,
// so they stay fully opaque even at 0% and under the Player camera.
TEST(HumanPlayerOpacityAlpha, NonTargetPlayersStayOpaque) {
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, false, 0), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, false, 50), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, false, 100), 1.0f);
}

// Switching away from the Player perspective (or losing a valid camera target)
// restores full opacity, so nobody is left transparent.
TEST(HumanPlayerOpacityAlpha, LeavingPlayerPerspectiveRestoresOpacity) {
  // A player faded at 0% under the Player camera...
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, true, 0), 0.0f);
  // ...is fully opaque again once the perspective is no longer Player, or once it
  // is no longer the camera target (a switch to another player).
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Broadcast, true, 0), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Vertical, true, 0), 1.0f);
  EXPECT_FLOAT_EQ(ResolveHumanPlayerOpacityAlpha(e_CameraPerspective_Player, false, 0), 1.0f);
}

}  // namespace
