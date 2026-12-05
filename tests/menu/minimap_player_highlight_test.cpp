// Tests for the minimap ("radar") player-highlight feature: a player whose
// above-player name indicator is currently rendered on the pitch must be drawn
// with a YELLOW outer ring (>= 3x the ordinary white ring) while every other
// player keeps the ordinary team sprite (red/blue centre + thin white ring).
//
// Two layers are covered:
//
//   1. Selection -- the pure MinimapAvatarSprite(teamID, nameIndicatorActive)
//      mapping the radar uses to pick each dot's sprite from that player's
//      above-player indicator state. This is the actual selection/state logic the
//      feature is built on: the radar reads the state per player each frame
//      (Player::IsNameIndicatorShown, the graphics-thread snapshot of the very
//      condition that renders the on-pitch name caption) and swaps the sprite
//      only when it flips. These tests exercise that mapping for both teams,
//      multiple highlighted players on a team, a highlighted CPU-controlled
//      opponent, and a state flip -- without needing a live match.
//
//   2. Sprite geometry -- the real sprite assets the radar loads, measured
//      radially, proving the highlighted sprite has a yellow ring at least 3x as
//      thick as the ordinary white ring, keeps the identical red/blue centre
//      colour, keeps the identical outer silhouette (so a highlighted dot never
//      changes size or position), and that the ordinary sprites are untouched
//      (white ring, not yellow).
//
// The geometry tests decode the PNGs with SDL2_image (the same loader the game
// uses) and are compiled only when SDL2 is available to this test target.

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "menu/ingame/minimapsettings.hpp"

using namespace blunted;

// ---------------------------------------------------------------------------
// 1. Selection: which sprite each player dot uses, from its indicator state.
// ---------------------------------------------------------------------------

TEST(MinimapHighlightSelection, HighlightedPlayerUsesHighlightSprite) {
  // An active above-player name indicator selects the highlighted (yellow-ring)
  // variant; no indicator selects the ordinary team sprite.
  EXPECT_STREQ(MinimapAvatarSprite(0, true), kMinimapAvatarSpriteTeam0Highlight);
  EXPECT_STREQ(MinimapAvatarSprite(1, true), kMinimapAvatarSpriteTeam1Highlight);
  EXPECT_STREQ(MinimapAvatarSprite(0, false), kMinimapAvatarSpriteTeam0);
  EXPECT_STREQ(MinimapAvatarSprite(1, false), kMinimapAvatarSpriteTeam1);
}

TEST(MinimapHighlightSelection, OrdinarySpriteIsTheExistingTeamSprite) {
  // The non-highlighted sprite is exactly the long-standing team asset, so an
  // ordinary player's dot is byte-for-byte the previous behaviour.
  EXPECT_STREQ(kMinimapAvatarSpriteTeam0, "media/menu/radar/p1.png");
  EXPECT_STREQ(kMinimapAvatarSpriteTeam1, "media/menu/radar/p2.png");
}

TEST(MinimapHighlightSelection, MultipleHighlightedPlayersOnSameTeam) {
  // Several players on one team can be highlighted at once (e.g. two human
  // controllers on the home team). Each dot is selected independently from its
  // own indicator state, so a mixed group yields exactly the highlighted sprite
  // for the highlighted players and the ordinary sprite for the rest.
  struct PlayerState {
    int team;
    bool indicator;
  };
  // Two human-controlled home players (team 0) highlighted, teammates not.
  const std::vector<PlayerState> homeTeam = {
      {0, true}, {0, true}, {0, false}, {0, false}, {0, false},
  };
  int highlightedCount = 0;
  for (const PlayerState& p : homeTeam) {
    const char* sprite = MinimapAvatarSprite(p.team, p.indicator);
    EXPECT_EQ(p.indicator, sprite == kMinimapAvatarSpriteTeam0Highlight);
    if (p.indicator) highlightedCount++;
  }
  EXPECT_EQ(highlightedCount, 2);

  // Same independence on the away team.
  const std::vector<PlayerState> awayTeam = {
      {1, false}, {1, true}, {1, false}, {1, true},
  };
  highlightedCount = 0;
  for (const PlayerState& p : awayTeam) {
    const char* sprite = MinimapAvatarSprite(p.team, p.indicator);
    EXPECT_EQ(p.indicator, sprite == kMinimapAvatarSpriteTeam1Highlight);
    if (p.indicator) highlightedCount++;
  }
  EXPECT_EQ(highlightedCount, 2);
}

TEST(MinimapHighlightSelection, HighlightedCpuOpponentUsesItsOwnTeamSprite) {
  // A CPU-controlled opponent's selected player gets a name indicator too (on a
  // team with no human gamers the indicator marks that team's designated
  // possession player). It must be highlighted with ITS OWN team's sprite, so it
  // still reads as an opponent (red centre) -- just with the yellow ring.
  EXPECT_STREQ(MinimapAvatarSprite(1, true), kMinimapAvatarSpriteTeam1Highlight);
  EXPECT_STREQ(MinimapAvatarSprite(1, true), "media/menu/radar/p2_highlight.png");
  // ...and it must not collapse onto team 0's highlight sprite.
  EXPECT_NE(MinimapAvatarSprite(1, true), kMinimapAvatarSpriteTeam0Highlight);
}

TEST(MinimapHighlightSelection, HighlightFollowsIndicatorStateChanges) {
  // The highlight is driven by the live indicator state, so when a player's
  // above-player name indicator appears or disappears (player switch, possession
  // change on a CPU side) the selected sprite flips and flips back.
  for (int team = 0; team < 2; team++) {
    const char* ordinary = MinimapAvatarSprite(team, false);
    const char* highlighted = MinimapAvatarSprite(team, true);
    EXPECT_NE(ordinary, highlighted);

    bool indicator = false;
    EXPECT_EQ(MinimapAvatarSprite(team, indicator), ordinary);
    indicator = true;  // player becomes controlled / selected
    EXPECT_EQ(MinimapAvatarSprite(team, indicator), highlighted);
    indicator = false;  // indicator hidden again
    EXPECT_EQ(MinimapAvatarSprite(team, indicator), ordinary);
  }
}

// ---------------------------------------------------------------------------
// 1b. Highlight modes -- MinimapHighlightActive combines the configured mode with
// the two per-player graphics-thread snapshots (name indicator shown, CPU-controlled
// active) to decide whether a dot is highlighted.
// ---------------------------------------------------------------------------

// The default mode is On, reproducing the historical behaviour for users with no
// saved value.
TEST(MinimapHighlightMode, DefaultIsOn) {
  EXPECT_EQ(e_Default_MinimapHighlightMode, e_MinimapHighlightMode::On);
  // Sanitizing a missing/empty stored value yields On.
  EXPECT_EQ(SanitizeMinimapHighlightMode(""), e_MinimapHighlightMode::On);
}

// Off disables every highlight: no dot is highlighted regardless of its indicator
// or CPU state.
TEST(MinimapHighlightMode, OffDisablesEveryHighlight) {
  for (bool indicatorShown : {false, true}) {
    for (bool cpuActive : {false, true}) {
      EXPECT_FALSE(MinimapHighlightActive(e_MinimapHighlightMode::Off, indicatorShown, cpuActive))
          << "Off must never highlight (indicator=" << indicatorShown
          << ", cpuActive=" << cpuActive << ")";
    }
  }
}

// On preserves the current behaviour exactly: highlight every player whose
// above-player name indicator is visible, regardless of CPU involvement.
TEST(MinimapHighlightMode, OnHighlightsEveryVisibleIndicator) {
  for (bool cpuActive : {false, true}) {
    EXPECT_TRUE(MinimapHighlightActive(e_MinimapHighlightMode::On, true, cpuActive))
        << "On must highlight a visible indicator (cpuActive=" << cpuActive << ")";
    EXPECT_FALSE(MinimapHighlightActive(e_MinimapHighlightMode::On, false, cpuActive))
        << "On must not highlight a hidden indicator (cpuActive=" << cpuActive << ")";
  }
}

// On, except CPU highlights human-controlled active players (indicator shown and
// not the CPU-controlled active player).
TEST(MinimapHighlightMode, OnExceptCpuHighlightsHumanControlledPlayers) {
  // A human-controlled active player: indicator shown, not CPU-active.
  EXPECT_TRUE(MinimapHighlightActive(e_MinimapHighlightMode::OnExceptCpu, true, false));
  // A non-active player is never highlighted.
  EXPECT_FALSE(MinimapHighlightActive(e_MinimapHighlightMode::OnExceptCpu, false, false));
}

// On, except CPU excludes the CPU-controlled designated active player: its name
// indicator is shown, but the yellow ring is suppressed.
TEST(MinimapHighlightMode, OnExceptCpuExcludesCpuControlledActivePlayer) {
  // The CPU opponent's designated active player: indicator shown AND CPU-active.
  EXPECT_FALSE(MinimapHighlightActive(e_MinimapHighlightMode::OnExceptCpu, true, true));
  // The same player IS highlighted under On (the historical behaviour), so the
  // mode is what suppresses it -- not a change to the indicator itself.
  EXPECT_TRUE(MinimapHighlightActive(e_MinimapHighlightMode::On, true, true));
}

// Multiple human-controlled active players are all highlighted under OnExceptCpu:
// the CPU exception suppresses only genuinely CPU-active dots, never a human one.
TEST(MinimapHighlightMode, OnExceptCpuHighlightsAllHumanControlledPlayers) {
  struct PlayerState {
    bool indicatorShown;
    bool cpuActive;
  };
  // Two human-controlled home players (indicator shown, not CPU-active) plus a
  // CPU opponent's designated player and two inactive players.
  const std::vector<PlayerState> players = {
      {true, false},   // human-controlled active -> highlighted
      {true, false},   // human-controlled active -> highlighted
      {true, true},    // CPU-controlled active   -> suppressed
      {false, false},  // inactive                -> not highlighted
      {false, false},  // inactive                -> not highlighted
  };
  int highlighted = 0;
  for (const PlayerState& p : players) {
    if (MinimapHighlightActive(e_MinimapHighlightMode::OnExceptCpu, p.indicatorShown,
                               p.cpuActive))
      highlighted++;
  }
  EXPECT_EQ(highlighted, 2);
}

// Changing the setting changes the selected sprite for the same player state: the
// CPU-controlled active player flips between its highlight and ordinary sprite as
// the mode moves On -> OnExceptCpu -> Off, without any change to its indicator.
TEST(MinimapHighlightMode, ChangingModeUpdatesSelectedSprite) {
  const int team = 1;  // CPU opponent's team
  // The CPU-controlled active player: indicator shown, CPU-active.
  const bool indicatorShown = true;
  const bool cpuActive = true;

  const char* onSprite =
      MinimapAvatarSprite(team, MinimapHighlightActive(e_MinimapHighlightMode::On,
                                                       indicatorShown, cpuActive));
  const char* exceptCpuSprite =
      MinimapAvatarSprite(team, MinimapHighlightActive(e_MinimapHighlightMode::OnExceptCpu,
                                                       indicatorShown, cpuActive));
  const char* offSprite = MinimapAvatarSprite(
      team, MinimapHighlightActive(e_MinimapHighlightMode::Off, indicatorShown, cpuActive));

  EXPECT_EQ(onSprite, kMinimapAvatarSpriteTeam1Highlight);
  EXPECT_EQ(exceptCpuSprite, kMinimapAvatarSpriteTeam1);  // suppressed -> ordinary
  EXPECT_EQ(offSprite, kMinimapAvatarSpriteTeam1);        // disabled  -> ordinary
  EXPECT_NE(onSprite, exceptCpuSprite);
}

// Stable serialized names round-trip through the sanitizer.
TEST(MinimapHighlightMode, SerializedNamesRoundTrip) {
  EXPECT_STREQ(MinimapHighlightModeName(e_MinimapHighlightMode::Off), "off");
  EXPECT_STREQ(MinimapHighlightModeName(e_MinimapHighlightMode::On), "on");
  EXPECT_STREQ(MinimapHighlightModeName(e_MinimapHighlightMode::OnExceptCpu), "on_except_cpu");

  EXPECT_EQ(SanitizeMinimapHighlightMode("off"), e_MinimapHighlightMode::Off);
  EXPECT_EQ(SanitizeMinimapHighlightMode("on"), e_MinimapHighlightMode::On);
  EXPECT_EQ(SanitizeMinimapHighlightMode("on_except_cpu"), e_MinimapHighlightMode::OnExceptCpu);
}

// Missing, malformed or out-of-range stored values fall back to On.
TEST(MinimapHighlightMode, InvalidValuesFallBackToOn) {
  EXPECT_EQ(SanitizeMinimapHighlightMode(""), e_MinimapHighlightMode::On);
  EXPECT_EQ(SanitizeMinimapHighlightMode("sometimes"), e_MinimapHighlightMode::On);
  EXPECT_EQ(SanitizeMinimapHighlightMode("OFF"), e_MinimapHighlightMode::On);  // case-sensitive keys
  EXPECT_EQ(MinimapHighlightModeFromValue(-1), e_MinimapHighlightMode::On);
  EXPECT_EQ(MinimapHighlightModeFromValue(3), e_MinimapHighlightMode::On);
  EXPECT_EQ(MinimapHighlightModeFromValue(99), e_MinimapHighlightMode::On);
  // In-range values map directly.
  EXPECT_EQ(MinimapHighlightModeFromValue(0), e_MinimapHighlightMode::Off);
  EXPECT_EQ(MinimapHighlightModeFromValue(1), e_MinimapHighlightMode::On);
  EXPECT_EQ(MinimapHighlightModeFromValue(2), e_MinimapHighlightMode::OnExceptCpu);
}

// ---------------------------------------------------------------------------
// 2. Sprite geometry: measure the real assets the radar loads.
// ---------------------------------------------------------------------------

#ifdef GF_MINIMAP_HIGHLIGHT_PNG_TESTS

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

namespace {

// Loads a sprite and returns it as a raw RGBA buffer plus dimensions, so the
// tests can measure it without depending on SDL surface locking semantics.
struct RgbaImage {
  int w = 0, h = 0;
  std::vector<unsigned char> pixels;  // RGBA, row-major, w*h*4

  bool Load(const std::string& path) {
    SDL_Surface* surface = IMG_Load(path.c_str());
    if (!surface) return false;
    w = surface->w;
    h = surface->h;
    pixels.resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        Uint8 r = 0, g = 0, b = 0, a = 0;
        // Decode via SDL_GetRGBA so any source pixel format works.
        Uint8* p = reinterpret_cast<Uint8*>(surface->pixels) + y * surface->pitch +
                   x * surface->format->BytesPerPixel;
        Uint32 raw = 0;
        for (int i = 0; i < surface->format->BytesPerPixel; i++)
          raw |= static_cast<Uint32>(p[i]) << (8 * i);
        SDL_GetRGBA(raw, surface->format, &r, &g, &b, &a);
        const size_t o = (static_cast<size_t>(y) * w + x) * 4;
        pixels[o + 0] = r;
        pixels[o + 1] = g;
        pixels[o + 2] = b;
        pixels[o + 3] = a;
      }
    }
    SDL_FreeSurface(surface);
    return true;
  }

  void At(int x, int y, unsigned char& r, unsigned char& g, unsigned char& b,
          unsigned char& a) const {
    const size_t o = (static_cast<size_t>(y) * w + x) * 4;
    r = pixels[o + 0];
    g = pixels[o + 1];
    b = pixels[o + 2];
    a = pixels[o + 3];
  }
};

// Average RGB over the ring of pixels at integer `radius` from the sprite
// centre, ignoring transparent pixels (alpha <= 40). Returns false if that ring
// has no opaque pixels (outside the sprite).
bool RadialAverage(const RgbaImage& img, int radius, int& r, int& g, int& b) {
  const float cx = (img.w - 1) / 2.0f, cy = (img.h - 1) / 2.0f;
  long sr = 0, sg = 0, sb = 0;
  int n = 0;
  const int samples = 256;
  for (int k = 0; k < samples; k++) {
    const float ang = 2.0f * 3.14159265f * k / samples;
    const int x = static_cast<int>(cx + radius * std::cos(ang) + 0.5f);
    const int y = static_cast<int>(cy + radius * std::sin(ang) + 0.5f);
    if (x < 0 || y < 0 || x >= img.w || y >= img.h) continue;
    unsigned char pr, pg, pb, pa;
    img.At(x, y, pr, pg, pb, pa);
    if (pa <= 40) continue;
    sr += pr;
    sg += pg;
    sb += pb;
    n++;
  }
  if (n == 0) return false;
  r = static_cast<int>(sr / n);
  g = static_cast<int>(sg / n);
  b = static_cast<int>(sb / n);
  return true;
}

// Number of integer-radius steps, scanning outward, that the ring colour
// occupies. The white and yellow rings are each a single contiguous band, and
// neither the team-coloured centre nor the dark outline matches the classifier,
// so this count is the ring's thickness in sprite pixels.
int RingThickness(const RgbaImage& img, bool yellow) {
  auto isRing = [yellow](int r, int g, int b) {
    return yellow ? (r > 200 && g > 170 && b < 90) : (r > 200 && g > 200 && b > 200);
  };
  int count = 0;
  const int maxRadius = (img.w < img.h ? img.w : img.h) / 2 + 1;
  for (int radius = 0; radius <= maxRadius; radius++) {
    int r, g, b;
    if (!RadialAverage(img, radius, r, g, b)) continue;
    if (isRing(r, g, b)) count++;
  }
  return count;
}

// Centre colour (radius 0) of a sprite.
void CentreColour(const RgbaImage& img, int& r, int& g, int& b) {
  RadialAverage(img, 0, r, g, b);
}

bool IsYellow(int r, int g, int b) { return r > 200 && g > 170 && b < 90; }

// The sprite tests run with WORKING_DIRECTORY = the repository root, where the
// shipped assets live under data/. MinimapAvatarSprite returns the game's logical
// media path ("media/menu/radar/..."), so prefix data/ to load the same file from
// the source tree.
std::string SourceAssetPath(const char* logicalPath) {
  return std::string("data/") + logicalPath;
}

}  // namespace

// The highlighted sprite's yellow ring must be at least 3x as thick as the
// ordinary white ring, for BOTH teams.
TEST(MinimapHighlightSprite, YellowRingAtLeastThreeTimesWhiteRing) {
  for (int team = 0; team < 2; team++) {
    const std::string normalPath = SourceAssetPath(MinimapAvatarSprite(team, false));
    const std::string highlightPath = SourceAssetPath(MinimapAvatarSprite(team, true));
    RgbaImage normal, highlight;
    ASSERT_TRUE(normal.Load(normalPath)) << normalPath;
    ASSERT_TRUE(highlight.Load(highlightPath)) << highlightPath;

    const int whiteThickness = RingThickness(normal, /*yellow=*/false);
    const int yellowThickness = RingThickness(highlight, /*yellow=*/true);
    ASSERT_GT(whiteThickness, 0) << "ordinary sprite must have a white ring";
    ASSERT_GT(yellowThickness, 0) << "highlight sprite must have a yellow ring";
    EXPECT_GE(yellowThickness, 3 * whiteThickness)
        << "team " << team << ": yellow ring (" << yellowThickness
        << "px) must be >= 3x the white ring (" << whiteThickness << "px)";
  }
}

// The highlighted sprite must keep the team-coloured centre (red/blue), identical
// to the ordinary sprite, and that centre must not itself be yellow.
TEST(MinimapHighlightSprite, CentreColourPreserved) {
  for (int team = 0; team < 2; team++) {
    RgbaImage normal, highlight;
    ASSERT_TRUE(normal.Load(SourceAssetPath(MinimapAvatarSprite(team, false))));
    ASSERT_TRUE(highlight.Load(SourceAssetPath(MinimapAvatarSprite(team, true))));

    int nr, ng, nb, hr, hg, hb;
    CentreColour(normal, nr, ng, nb);
    CentreColour(highlight, hr, hg, hb);
    // Same centre colour as the ordinary sprite (preserved, not recoloured).
    EXPECT_NEAR(hr, nr, 1) << "team " << team << " centre R changed";
    EXPECT_NEAR(hg, ng, 1) << "team " << team << " centre G changed";
    EXPECT_NEAR(hb, nb, 1) << "team " << team << " centre B changed";
    // The centre is still the team colour, not the yellow ring colour.
    EXPECT_FALSE(IsYellow(hr, hg, hb)) << "team " << team << " centre became yellow";
  }
  // And the two teams keep distinct centre colours (blue vs red).
  RgbaImage home, away;
  ASSERT_TRUE(home.Load(SourceAssetPath(MinimapAvatarSprite(0, true))));
  ASSERT_TRUE(away.Load(SourceAssetPath(MinimapAvatarSprite(1, true))));
  int hr, hg, hb, ar, ag, ab;
  CentreColour(home, hr, hg, hb);
  CentreColour(away, ar, ag, ab);
  EXPECT_GT(hb, hr) << "team 0 centre should be blue-dominant";
  EXPECT_GT(ar, ag) << "team 1 centre should be red-dominant";
}

// The ordinary (non-highlighted) sprites must be untouched: a white ring and no
// yellow ring, so an ordinary player's dot is exactly the previous behaviour.
TEST(MinimapHighlightSprite, OrdinarySpriteKeepsWhiteNotYellowRing) {
  for (int team = 0; team < 2; team++) {
    RgbaImage normal;
    ASSERT_TRUE(normal.Load(SourceAssetPath(MinimapAvatarSprite(team, false))));
    EXPECT_GT(RingThickness(normal, /*yellow=*/false), 0)
        << "ordinary sprite must keep a white ring";
    EXPECT_EQ(RingThickness(normal, /*yellow=*/true), 0)
        << "ordinary sprite must not have a yellow ring";
  }
}

// A highlighted dot must keep the identical outer silhouette (alpha channel) as
// the ordinary sprite, so swapping sprites never changes a dot's on-screen size
// or position -- only its ring colour/thickness.
TEST(MinimapHighlightSprite, HighlightSpriteKeepsOuterSilhouette) {
  for (int team = 0; team < 2; team++) {
    RgbaImage normal, highlight;
    ASSERT_TRUE(normal.Load(SourceAssetPath(MinimapAvatarSprite(team, false))));
    ASSERT_TRUE(highlight.Load(SourceAssetPath(MinimapAvatarSprite(team, true))));
    ASSERT_EQ(normal.w, highlight.w);
    ASSERT_EQ(normal.h, highlight.h);
    for (int y = 0; y < normal.h; y++) {
      for (int x = 0; x < normal.w; x++) {
        unsigned char nr, ng, nb, na, hr, hg, hb, ha;
        normal.At(x, y, nr, ng, nb, na);
        highlight.At(x, y, hr, hg, hb, ha);
        EXPECT_EQ(na, ha) << "team " << team << " alpha differs at (" << x << "," << y << ")";
      }
    }
  }
}

#endif  // GF_MINIMAP_HIGHLIGHT_PNG_TESTS