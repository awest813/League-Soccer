// Tests for the minimap ("radar") position / size / orientation settings: the
// configuration keys must default to the historical minimap (Bottom, 100%,
// Horizontal) for existing users, round-trip every supported value, fall back
// safely on malformed or out-of-range values, and stay independent of each other
// and of the camera preset/perspective keys.
//
// Also covers the pure layout-geometry and pitch->minimap coordinate mapping
// helpers in menu/ingame/minimapsettings.hpp, including the requirement that a
// vertical minimap places the top goal at the top and the bottom goal at the
// bottom (the Vertical-camera convention) while a horizontal minimap keeps the
// Broadcast convention.
//
// Uses blunted::Properties directly (the same configuration mechanism Match
// reads at construction and CameraPage writes on change).

#include <cmath>
#include <string>

#include <gtest/gtest.h>

#include "base/properties.hpp"
#include "menu/ingame/minimapsettings.hpp"
#include "onthepitch/cameraperspective.hpp"

using namespace blunted;

namespace {

using blunted::e_CameraPerspective_Broadcast;
using blunted::e_CameraPerspective_Vertical;
using blunted::e_MinimapOrientation;
using blunted::e_MinimapPosition;
using blunted::MinimapLayout;
using blunted::Properties;

constexpr float kPitchHalfW = 55.0f;  // long axis (goals at the x ends)
constexpr float kPitchHalfH = 36.0f;  // short axis

// The pitch centre maps to the middle of the minimap in both orientations.
TEST(MinimapCoordinateMapping, CentreMapsToCentre) {
  float x = 0.0f, y = 0.0f;
  MinimapMapPitchToRadar(0.0f, 0.0f, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Horizontal, x,
                         y);
  EXPECT_FLOAT_EQ(x, 0.5f);
  EXPECT_FLOAT_EQ(y, 0.5f);
  MinimapMapPitchToRadar(0.0f, 0.0f, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Vertical, x,
                         y);
  EXPECT_FLOAT_EQ(x, 0.5f);
  EXPECT_FLOAT_EQ(y, 0.5f);
}

// Horizontal orientation keeps the Broadcast convention: the long axis runs
// left-to-right, so team 0's goal (world -x) is at the left and team 1's goal
// (world +x) at the right, and world +y (far touchline) is at the top.
TEST(MinimapCoordinateMapping, HorizontalMatchesBroadcastConvention) {
  float x = 0.0f, y = 0.0f;
  MinimapMapPitchToRadar(-kPitchHalfW, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_LT(x, 0.5f);
  EXPECT_FLOAT_EQ(y, 0.5f);
  MinimapMapPitchToRadar(kPitchHalfW, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_GT(x, 0.5f);
  EXPECT_FLOAT_EQ(y, 0.5f);
  MinimapMapPitchToRadar(0.0f, kPitchHalfH, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_FLOAT_EQ(x, 0.5f);
  EXPECT_LT(y, 0.5f);  // far touchline at the top (y grows downward)
}

// Vertical orientation uses the Vertical-camera convention: the long axis runs
// bottom-to-top. The Vertical camera looks along +X from behind the -X goal, so
// the far goal (world +x) is at the top of the screen and the near goal (world
// -x) at the bottom; the minimap matches that exactly.
TEST(MinimapCoordinateMapping, VerticalPlacesTopGoalAtTop) {
  float x = 0.0f, y = 0.0f;
  MinimapMapPitchToRadar(kPitchHalfW, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Vertical, x, y);
  EXPECT_FLOAT_EQ(x, 0.5f);
  EXPECT_LT(y, 0.5f);  // far goal (+x) appears at the top
  MinimapMapPitchToRadar(-kPitchHalfW, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Vertical, x, y);
  EXPECT_FLOAT_EQ(x, 0.5f);
  EXPECT_GT(y, 0.5f);  // near goal (-x) appears at the bottom
}

// The vertical marker mapping and the rotated background must agree. A vertical
// background is the source texture rotated -90. Measured against SDL_gfx (which
// rotates clockwise for positive angles), a -90 rotation sends the texture's right
// edge (world +x) to the TOP, its left edge (world -x) to the bottom, its top edge
// (world +y) to the RIGHT, and its bottom edge (world -y) to the left. The marker
// mapping must place those same world axes at those same screen positions, so a
// marker sits on the matching spot of the pitch.
TEST(MinimapCoordinateMapping, VerticalMarkersAlignWithRotatedBackground) {
  struct WorldPoint {
    float wx, wy;
    float textureNx, textureNy;  // where the rotated background shows this point (0..1, y down)
  };
  // Background fraction after the -90 rotation: rotated_x = 1 - y_frac,
  // rotated_y = x_frac (x_frac/y_frac are the original landscape texture fractions).
  const WorldPoint points[] = {
      // world x, world y, rotated-x, rotated-y
      {kPitchHalfW, 0.0f, 0.5f, 0.0f},         // far goal (+x): top centre
      {-kPitchHalfW, 0.0f, 0.5f, 1.0f},        // near goal (-x): bottom centre
      {0.0f, kPitchHalfH, 0.0f, 0.5f},         // world +y touchline: left
      {0.0f, -kPitchHalfH, 1.0f, 0.5f},        // world -y touchline: right
      {kPitchHalfW, kPitchHalfH, 0.0f, 0.0f},  // +x/+y corner: top-left
  };
  for (const WorldPoint& p : points) {
    float x = 0.0f, y = 0.0f;
    MinimapMapPitchToRadar(p.wx, p.wy, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Vertical, x,
                           y);
    // Both markers and background share the same 2% inset, so compare the mapped
    // position against the background fraction shifted by that inset.
    EXPECT_NEAR(x, p.textureNx * 0.96f + 0.02f, 0.001f)
        << "world (" << p.wx << "," << p.wy << ") horizontal mismatch";
    EXPECT_NEAR(y, p.textureNy * 0.96f + 0.02f, 0.001f)
        << "world (" << p.wx << "," << p.wy << ") vertical mismatch";
  }
}

// The pitch markings do NOT fill the whole background texture: measured on
// radar.png the goal lines sit at x=22.5/1077.5 and the touchlines at y=14.5/704.5,
// leaving a ~2% margin each side. The world pitch must map onto that central field
// region (not the full texture), so a player standing OUTSIDE the pitch lands
// outside the drawn markings by the correct proportional amount, and a goalkeeper
// behind the goal line lands behind the drawn goal line rather than out in the
// margin. These tests use the measured texture geometry (field = 1055/1100 wide,
// 690/720 tall => a 2% margin) rather than the implementation's own constant.
TEST(MinimapCoordinateMapping, PlayableFieldCalibrationMatchesTextureMargins) {
  // Measured radar.png geometry (landscape).
  const float texW = 1100.0f, texH = 720.0f;
  const float goalLineL = 22.5f, goalLineR = 1077.5f;    // goal lines (vertical, x)
  const float touchTop = 14.5f, touchBot = 704.5f;       // touchlines (horizontal, y)
  const float fieldFx = (goalLineR - goalLineL) / texW;  // 1055/1100
  const float fieldFy = (touchBot - touchTop) / texH;    // 690/720
  // The world pitch occupies the same central fraction on both axes.
  EXPECT_NEAR(fieldFx, kMinimapFieldFraction, 0.005f);
  EXPECT_NEAR(fieldFy, kMinimapFieldFraction, 0.005f);

  // A point exactly on a pitch boundary must land exactly on the drawn marking.
  struct EdgePoint {
    float wx, wy, expectedX, expectedY;
  };
  const EdgePoint edges[] = {
      // horizontal: goal lines map to the drawn goal lines' box fraction
      {-kPitchHalfW, 0.0f, goalLineL / texW, 0.5f},
      {kPitchHalfW, 0.0f, goalLineR / texW, 0.5f},
      // horizontal: touchlines map to the drawn touchlines' box fraction
      {0.0f, kPitchHalfH, 0.5f, touchTop / texH},
      {0.0f, -kPitchHalfH, 0.5f, touchBot / texH},
  };
  for (const EdgePoint& e : edges) {
    float x = 0.0f, y = 0.0f;
    MinimapMapPitchToRadar(e.wx, e.wy, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Horizontal,
                           x, y);
    EXPECT_NEAR(x, e.expectedX, 0.002f) << "boundary x for world (" << e.wx << "," << e.wy << ")";
    EXPECT_NEAR(y, e.expectedY, 0.002f) << "boundary y for world (" << e.wx << "," << e.wy << ")";
  }
}

// A goalkeeper standing behind a goal line (outside the pitch) must map BEHIND the
// drawn goal line -- i.e. into the margin between the goal line and the texture
// edge -- by the correct proportional amount, not onto the goal line and not
// clamped to it. Uses the measured world-to-texture scale (~9.59 px per metre).
TEST(MinimapCoordinateMapping, GoalkeeperBehindGoalLineMapsIntoMargin) {
  const float texW = 1100.0f;
  const float goalLineL = 22.5f, goalLineR = 1077.5f;
  const float pxPerMetre = (goalLineR - goalLineL) / (2.0f * kPitchHalfW);
  // A keeper 2 metres behind the right goal line (world x beyond +pitchHalfW).
  const float behindMetres = 2.0f;
  float x = 0.0f, y = 0.0f;
  MinimapMapPitchToRadar(kPitchHalfW + behindMetres, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  const float goalLineXFrac = goalLineR / texW;
  const float expectedXFrac = (goalLineR + behindMetres * pxPerMetre) / texW;
  EXPECT_GT(x, goalLineXFrac) << "keeper must be outside (right of) the drawn goal line";
  EXPECT_NEAR(x, expectedXFrac, 0.002f);
  // Still inside the texture (not pushed off the image).
  EXPECT_LT(x, 1.0f);
}

// A player standing outside a touchline to take a throw-in must map OUTSIDE the
// drawn touchline by the correct proportional amount, in every orientation, rather
// than being pulled inside the pitch.
TEST(MinimapCoordinateMapping, ThrowInPlayerOutsideTouchlineMapsOutside) {
  const float texW = 1100.0f, texH = 720.0f;
  const float touchTop = 14.5f, touchBot = 704.5f;
  const float goalLineL = 22.5f, goalLineR = 1077.5f;
  const float pxPerMetreX = (goalLineR - goalLineL) / (2.0f * kPitchHalfW);
  const float pxPerMetreY = (touchBot - touchTop) / (2.0f * kPitchHalfH);
  const float outside = 1.0f;  // metres beyond the touchline (the texture margin is ~1.54 m)

  // Horizontal: +y is the far (top) touchline, -y the near (bottom) one.
  float x = 0.0f, y = 0.0f;
  MinimapMapPitchToRadar(0.0f, kPitchHalfH + outside, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_LT(y, touchTop / texH) << "throw-in taker must be above the drawn far touchline";
  EXPECT_NEAR(y, (touchTop - outside * pxPerMetreY) / texH, 0.002f);
  EXPECT_GT(y, 0.0f);  // still on the image (1 m < the ~1.54 m texture margin)

  MinimapMapPitchToRadar(0.0f, -kPitchHalfH - outside, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_GT(y, touchBot / texH) << "throw-in taker must be below the drawn near touchline";
  EXPECT_NEAR(y, (touchBot + outside * pxPerMetreY) / texH, 0.002f);
  EXPECT_LT(y, 1.0f);

  // A larger overshoot maps proportionally further out (off the image edge), which
  // is the correct projection -- it must not be clamped back onto the pitch.
  MinimapMapPitchToRadar(0.0f, kPitchHalfH + 4.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_LT(y, (touchTop - outside * pxPerMetreY) / texH) << "further out must map further out";

  // Vertical: the short axis (world y) is now horizontal, so the throw-in taker is
  // outside the left/right pitch markings instead.
  MinimapMapPitchToRadar(0.0f, kPitchHalfH + outside, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Vertical, x, y);
  EXPECT_LT(x, touchTop / texW) << "vertical throw-in taker must be left of the drawn marking";
  MinimapMapPitchToRadar(0.0f, -kPitchHalfH - outside, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Vertical, x, y);
  EXPECT_GT(x, touchBot / texW) << "vertical throw-in taker must be right of the drawn marking";
}

// --- shared on-screen geometry model (ComputeMinimapScreenGeometry) ----------
//
// The background, player markers and ball must all derive from ONE screen-pixel
// geometry so they can never diverge. These tests use a real 1920x1080 window and
// exercise the actual WorldToScreenPixels transform the radar uses for markers,
// comparing it against the background rectangle the texture is drawn into.

namespace {

const int kWinW = 1920;
const int kWinH = 1080;

// A marker's container-relative percent (what Put() feeds SetPosition) must
// round-trip through the GUI's anisotropic percent->pixel conversion to the same
// screen pixel the shared geometry produced. This mirrors Gui2WindowManager::
// GetCoordinates (width scales by canvas width, height by canvas height).
void ContainerPercentToScreen(float containerRelXPercent, float containerRelYPercent,
                              const MinimapScreenGeometry& geom, float& screenX, float& screenY) {
  screenX = geom.BackgroundX + containerRelXPercent * 0.01f * kWinW;
  screenY = geom.BackgroundY + containerRelYPercent * 0.01f * kWinH;
}

// The pixel size a marker requests (square) renders to, after the anisotropic
// percent conversion: width uses canvas width, height uses canvas height.
void MarkerPixelSize(float sizePx, float& wPx, float& hPx) {
  const float wPercent = sizePx * 100.0f / kWinW;
  const float hPercent = sizePx * 100.0f / kWinH;
  wPx = wPercent * 0.01f * kWinW;
  hPx = hPercent * 0.01f * kWinH;
}

// Convenience wrapper for WorldToScreenPixels.
void ProjectWorld(const MinimapScreenGeometry& geom, float wx, float wy,
                  e_MinimapOrientation orientation, float& sx, float& sy) {
  geom.WorldToScreenPixels(wx, wy, orientation, sx, sy);
}

}  // namespace

// A marker placed on a pitch boundary must land exactly on the background's drawn
// marking, in BOTH orientations -- proving background and markers share one screen
// coordinate system rather than two independent transforms.
TEST(MinimapScreenGeometry, BoundaryMarkersLandOnBackgroundMarkings) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    const MinimapScreenGeometry geom =
        ComputeMinimapScreenGeometry(kWinW, kWinH, e_MinimapPosition::Bottom, orientation, 100);
    const float left = geom.FieldX;
    const float right = geom.FieldX + geom.FieldW;
    const float top = geom.FieldY;
    const float bottom = geom.FieldY + geom.FieldH;
    const float centreX = geom.FieldX + geom.FieldW * 0.5f;
    const float centreY = geom.FieldY + geom.FieldH * 0.5f;

    // (world x, world y, expected screen x, expected screen y). The convention is
    // the verified one: Horizontal long axis (world x) left-to-right with +x at the
    // right goal and +y at the top touchline; Vertical long axis bottom-to-top with
    // far goal (+x) at the top and +y at the left touchline.
    struct Edge {
      float wx, wy, ex, ey;
    };
    const Edge edges[] = {
        {kPitchHalfW, 0.0f, orientation == e_MinimapOrientation::Horizontal ? right : centreX,
         orientation == e_MinimapOrientation::Horizontal ? centreY : top},
        {-kPitchHalfW, 0.0f, orientation == e_MinimapOrientation::Horizontal ? left : centreX,
         orientation == e_MinimapOrientation::Horizontal ? centreY : bottom},
        {0.0f, kPitchHalfH, orientation == e_MinimapOrientation::Horizontal ? centreX : left,
         orientation == e_MinimapOrientation::Horizontal ? top : centreY},
        {0.0f, -kPitchHalfH, orientation == e_MinimapOrientation::Horizontal ? centreX : right,
         orientation == e_MinimapOrientation::Horizontal ? bottom : centreY},
    };
    for (const Edge& e : edges) {
      float sx = 0.0f, sy = 0.0f;
      geom.WorldToScreenPixels(e.wx, e.wy, orientation, sx, sy);
      EXPECT_NEAR(sx, e.ex, 0.5f) << "boundary marker x for world (" << e.wx << "," << e.wy << ")";
      EXPECT_NEAR(sy, e.ey, 0.5f) << "boundary marker y for world (" << e.wx << "," << e.wy << ")";
    }
  }
}

// Vertical world-coordinate movement must translate to the correct screen-pixel
// direction AND the correct proportional distance: the long axis (world x) runs
// bottom-to-top and the short axis (world y) left-to-right, each scaled by the
// field's on-screen pixel size.
TEST(MinimapScreenGeometry, VerticalWorldMovementDirectionAndDistance) {
  const MinimapScreenGeometry geom = ComputeMinimapScreenGeometry(
      kWinW, kWinH, e_MinimapPosition::Bottom, e_MinimapOrientation::Vertical, 100);
  float centreX = 0.0f, centreY = 0.0f, farX = 0.0f, farY = 0.0f;
  geom.WorldToScreenPixels(0.0f, 0.0f, e_MinimapOrientation::Vertical, centreX, centreY);
  geom.WorldToScreenPixels(kPitchHalfW, 0.0f, e_MinimapOrientation::Vertical, farX, farY);
  // Long axis (world +x = far goal) moves UP the screen (smaller y), not sideways.
  EXPECT_NEAR(farX, centreX, 0.5f) << "long-axis movement must stay on the vertical centre line";
  EXPECT_LT(farY, centreY) << "far goal (+x) must be above the centre";
  // The full goal-to-goal distance spans the field height exactly (far goal is
  // above, so near-goal y minus far-goal y equals the field height).
  float nearX = 0.0f, nearY = 0.0f;
  geom.WorldToScreenPixels(-kPitchHalfW, 0.0f, e_MinimapOrientation::Vertical, nearX, nearY);
  EXPECT_NEAR(nearY - farY, geom.FieldH, 0.5f) << "goal-to-goal spans the field height";
  // Short axis (world +y) moves LEFT (smaller x).
  float plusYx = 0.0f, plusYy = 0.0f, minusYx = 0.0f, minusYy = 0.0f;
  geom.WorldToScreenPixels(0.0f, kPitchHalfH, e_MinimapOrientation::Vertical, plusYx, plusYy);
  geom.WorldToScreenPixels(0.0f, -kPitchHalfH, e_MinimapOrientation::Vertical, minusYx, minusYy);
  EXPECT_LT(plusYx, minusYx) << "world +y must be left of world -y";
  EXPECT_NEAR(minusYx - plusYx, geom.FieldW, 0.5f)
      << "touchline-to-touchline spans the field width";
}

// Players outside the pitch must remain OUTSIDE the drawn markings at the correct
// proportional distance (the field is a uniform-fraction inset of the box), in
// both orientations -- keeping the correct throw-in / goalkeeper behaviour.
TEST(MinimapScreenGeometry, OutsidePitchPlayersStayOutsideMarkings) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    const MinimapScreenGeometry geom =
        ComputeMinimapScreenGeometry(kWinW, kWinH, e_MinimapPosition::Bottom, orientation, 100);
    const float metresOutside = 2.0f;
    // Keeper behind the far goal line (world x beyond +pitchHalfW) is further
    // toward the far end than the goal line itself.
    float goalSX = 0.0f, goalSY = 0.0f, keeperSX = 0.0f, keeperSY = 0.0f;
    geom.WorldToScreenPixels(kPitchHalfW, 0.0f, orientation, goalSX, goalSY);
    geom.WorldToScreenPixels(kPitchHalfW + metresOutside, 0.0f, orientation, keeperSX, keeperSY);
    const float perMetreLong = (orientation == e_MinimapOrientation::Vertical)
                                   ? geom.FieldH / (2.0f * kPitchHalfW)
                                   : geom.FieldW / (2.0f * kPitchHalfW);
    if (orientation == e_MinimapOrientation::Vertical) {
      EXPECT_LT(keeperSY, goalSY) << "keeper must be further up (toward the far goal) than it";
      EXPECT_NEAR(goalSY - keeperSY, metresOutside * perMetreLong, 0.5f);
      EXPECT_LT(keeperSY, geom.FieldY) << "keeper must be outside (above) the field top";
    } else {
      EXPECT_GT(keeperSX, goalSX) << "keeper must be further right than the goal line";
      EXPECT_NEAR(keeperSX - goalSX, metresOutside * perMetreLong, 0.5f);
      EXPECT_GT(keeperSX, geom.FieldX + geom.FieldW) << "keeper must be outside the field right";
    }
    // Throw-in taker beyond the +y touchline is further out along the short axis.
    float touchSX = 0.0f, touchSY = 0.0f, throwSX = 0.0f, throwSY = 0.0f;
    geom.WorldToScreenPixels(0.0f, kPitchHalfH, orientation, touchSX, touchSY);
    geom.WorldToScreenPixels(0.0f, kPitchHalfH + metresOutside, orientation, throwSX, throwSY);
    const float perMetreShort = (orientation == e_MinimapOrientation::Vertical)
                                    ? geom.FieldW / (2.0f * kPitchHalfH)
                                    : geom.FieldH / (2.0f * kPitchHalfH);
    if (orientation == e_MinimapOrientation::Vertical) {
      EXPECT_LT(throwSX, touchSX) << "throw-in taker left of the touchline";
      EXPECT_NEAR(touchSX - throwSX, metresOutside * perMetreShort, 0.5f);
    } else {
      EXPECT_LT(throwSY, touchSY) << "throw-in taker above the touchline";
      EXPECT_NEAR(touchSY - throwSY, metresOutside * perMetreShort, 0.5f);
    }
  }
}

// Player and ball markers are square 64x64 sprites; they must retain a 1:1
// on-screen aspect ratio in both orientations (not stretched by the GUI's
// anisotropic percent->pixel conversion).
TEST(MinimapScreenGeometry, MarkersRetainSquareScreenProportions) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    for (int size : {100, 250}) {
      const MinimapScreenGeometry geom =
          ComputeMinimapScreenGeometry(kWinW, kWinH, e_MinimapPosition::Bottom, orientation, size);
      for (float markerPx : {geom.AvatarSizePx, geom.BallSizePx}) {
        float wPx = 0.0f, hPx = 0.0f;
        MarkerPixelSize(markerPx, wPx, hPx);
        EXPECT_NEAR(wPx, markerPx, 0.01f) << "marker on-screen width";
        EXPECT_NEAR(hPx, markerPx, 0.01f) << "marker on-screen height";
        EXPECT_NEAR(wPx / hPx, 1.0f, 0.001f) << "marker must stay square on screen";
      }
    }
  }
}

// Marker positions AND dimensions must scale coherently with the size setting:
// a world point keeps the same relative position within the box, and both the box
// and the markers grow by exactly the size multiplier.
TEST(MinimapScreenGeometry, MarkersAndDimensionsScaleCoherently) {
  const float wx = 12.0f, wy = -9.0f;
  float baseSx = 0.0f, baseSy = 0.0f;
  const MinimapScreenGeometry base = ComputeMinimapScreenGeometry(
      kWinW, kWinH, e_MinimapPosition::Bottom, e_MinimapOrientation::Vertical, 100);
  ProjectWorld(base, wx, wy, e_MinimapOrientation::Vertical, baseSx, baseSy);
  for (int size : {150, 200, 250}) {
    const float mult = size / 100.0f;
    const MinimapScreenGeometry scaled = ComputeMinimapScreenGeometry(
        kWinW, kWinH, e_MinimapPosition::Bottom, e_MinimapOrientation::Vertical, size);
    // Background scales by the multiplier (anchored bottom-centre, so the right
    // and bottom edges stay put while width/height grow).
    EXPECT_NEAR(scaled.BackgroundW, base.BackgroundW * mult, 0.5f) << "bg width scale";
    EXPECT_NEAR(scaled.BackgroundH, base.BackgroundH * mult, 0.5f) << "bg height scale";
    // Markers scale by the same multiplier.
    EXPECT_NEAR(scaled.AvatarSizePx, base.AvatarSizePx * mult, 0.1f) << "avatar scale";
    EXPECT_NEAR(scaled.BallSizePx, base.BallSizePx * mult, 0.1f) << "ball scale";
    // A world point keeps its relative offset from the box's bottom-right anchor.
    float sx = 0.0f, sy = 0.0f;
    ProjectWorld(scaled, wx, wy, e_MinimapOrientation::Vertical, sx, sy);
    const float baseRelX = (baseSx - base.BackgroundX) / base.BackgroundW;
    const float baseRelY = (baseSy - base.BackgroundY) / base.BackgroundH;
    const float scaledRelX = (sx - scaled.BackgroundX) / scaled.BackgroundW;
    const float scaledRelY = (sy - scaled.BackgroundY) / scaled.BackgroundH;
    EXPECT_NEAR(scaledRelX, baseRelX, 0.002f) << "marker relative x preserved";
    EXPECT_NEAR(scaledRelY, baseRelY, 0.002f) << "marker relative y preserved";
  }
}

// The pixel-space background dimensions must scale by exactly the requested size
// multiplier at every supported size, preserving the texture's aspect ratio.
TEST(MinimapScreenGeometry, BackgroundPixelDimensionsScaleBySizeMultiplier) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    const MinimapScreenGeometry base =
        ComputeMinimapScreenGeometry(kWinW, kWinH, e_MinimapPosition::Bottom, orientation, 100);
    for (int size : {150, 200, 250}) {
      const MinimapScreenGeometry scaled =
          ComputeMinimapScreenGeometry(kWinW, kWinH, e_MinimapPosition::Bottom, orientation, size);
      const float mult = size / 100.0f;
      EXPECT_NEAR(scaled.BackgroundW, base.BackgroundW * mult, 0.5f);
      EXPECT_NEAR(scaled.BackgroundH, base.BackgroundH * mult, 0.5f);
      // Aspect ratio is preserved at every size.
      EXPECT_NEAR(scaled.BackgroundW / scaled.BackgroundH, base.BackgroundW / base.BackgroundH,
                  0.001f);
    }
  }
}

// Horizontal geometry must remain unchanged from the original radar: a 100%
// horizontal minimap is 297x194 px on a 1920x1080 screen (short axis 18% of
// height, long axis from the 1100x720 texture aspect) with the landscape ratio.
TEST(MinimapScreenGeometry, HorizontalGeometryUnchanged) {
  const MinimapScreenGeometry geom = ComputeMinimapScreenGeometry(
      kWinW, kWinH, e_MinimapPosition::Bottom, e_MinimapOrientation::Horizontal, 100);
  EXPECT_NEAR(geom.BackgroundH, kWinH * 0.18f, 0.5f) << "short axis 18% of window height";
  EXPECT_NEAR(geom.BackgroundW, geom.BackgroundH * (1100.0f / 720.0f), 0.5f) << "texture aspect";
  EXPECT_NEAR(geom.BackgroundW, 297.0f, 1.0f) << "matches the original radar width";
  EXPECT_GT(geom.BackgroundW, geom.BackgroundH) << "landscape";
  // Vertical is the exact rotated twin: same footprint, axes swapped.
  const MinimapScreenGeometry vert = ComputeMinimapScreenGeometry(
      kWinW, kWinH, e_MinimapPosition::Bottom, e_MinimapOrientation::Vertical, 100);
  EXPECT_NEAR(vert.BackgroundW, geom.BackgroundH, 0.5f);
  EXPECT_NEAR(vert.BackgroundH, geom.BackgroundW, 0.5f);
}

// The playable field is a uniform-fraction inset, so the centre stays fixed and the
// four pitch boundaries land symmetrically -- no stretching of the field itself.
TEST(MinimapCoordinateMapping, FieldInsetIsUniformAndCentred) {
  float x = 0.0f, y = 0.0f;
  MinimapMapPitchToRadar(0.0f, 0.0f, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Horizontal, x,
                         y);
  EXPECT_FLOAT_EQ(x, 0.5f);
  EXPECT_FLOAT_EQ(y, 0.5f);
  // Equal distances either side of centre on both axes.
  MinimapMapPitchToRadar(kPitchHalfW, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  const float right = x;
  MinimapMapPitchToRadar(-kPitchHalfW, 0.0f, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_NEAR(right - 0.5f, 0.5f - x, 0.0001f);
  MinimapMapPitchToRadar(0.0f, kPitchHalfH, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  const float top = y;
  MinimapMapPitchToRadar(0.0f, -kPitchHalfH, kPitchHalfW, kPitchHalfH,
                         e_MinimapOrientation::Horizontal, x, y);
  EXPECT_NEAR(0.5f - top, y - 0.5f, 0.0001f);
}

// Horizontal markers must land on the matching fraction of the unrotated
// background (Broadcast convention), so markers stay on the pitch image. Both use
// the same 2% inset.
TEST(MinimapCoordinateMapping, HorizontalMarkersAlignWithBackground) {
  struct WorldPoint {
    float wx, wy, nx, ny;
  };
  const WorldPoint points[] = {
      {-kPitchHalfW, 0.0f, 0.0f, 0.5f},  // team 0's goal: left centre
      {kPitchHalfW, 0.0f, 1.0f, 0.5f},   // team 1's goal: right centre
      {0.0f, kPitchHalfH, 0.5f, 0.0f},   // far touchline: top centre
      {0.0f, -kPitchHalfH, 0.5f, 1.0f},  // near touchline: bottom centre
  };
  for (const WorldPoint& p : points) {
    float x = 0.0f, y = 0.0f;
    MinimapMapPitchToRadar(p.wx, p.wy, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Horizontal,
                           x, y);
    EXPECT_NEAR(x, p.nx * 0.96f + 0.02f, 0.001f);
    EXPECT_NEAR(y, p.ny * 0.96f + 0.02f, 0.001f);
  }
}

// The two orientations are genuine 90-degree views of the same pitch: the same
// world point maps to consistent, non-identical positions, and the short axis is
// preserved (world +y is on the same side relative to the long axis in both).
TEST(MinimapCoordinateMapping, OrientationsTransformConsistently) {
  struct Sample {
    float wx, wy;
  };
  const Sample samples[] = {{-20.0f, 10.0f}, {30.0f, -25.0f}, {0.0f, 18.0f}, {-55.0f, -36.0f}};
  for (const Sample& s : samples) {
    float hx, hy, vx, vy;
    MinimapMapPitchToRadar(s.wx, s.wy, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Horizontal,
                           hx, hy);
    MinimapMapPitchToRadar(s.wx, s.wy, kPitchHalfW, kPitchHalfH, e_MinimapOrientation::Vertical, vx,
                           vy);
    // Both stay inside the margin-inset unit square.
    for (float v : {hx, hy, vx, vy}) {
      EXPECT_GE(v, 0.02f - 1e-4f);
      EXPECT_LE(v, 0.98f + 1e-4f);
    }
    // World +y (left in vertical, top in horizontal) maps to smaller horizontal
    // and vertical radar coordinates respectively, preserving the arrangement.
    float hx2, hy2, vx2, vy2;
    MinimapMapPitchToRadar(s.wx, s.wy + 5.0f, kPitchHalfW, kPitchHalfH,
                           e_MinimapOrientation::Horizontal, hx2, hy2);
    MinimapMapPitchToRadar(s.wx, s.wy + 5.0f, kPitchHalfW, kPitchHalfH,
                           e_MinimapOrientation::Vertical, vx2, vy2);
    EXPECT_LT(hy2, hy);  // further +y -> higher (smaller y) on a horizontal minimap
    EXPECT_LT(vx2, vx);  // further +y -> further left (smaller x) on a vertical minimap
  }
}

// --- layout geometry --------------------------------------------------------

// The default (Bottom, 100%, Horizontal) reproduces the original minimap
// exactly: a 27.5 x 18 background centred at the bottom with a 4% bottom margin
// (the original background bottom edge sat at y=96).
TEST(MinimapLayout, DefaultReproducesOriginalRadar) {
  const MinimapLayout layout = ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                                                    e_MinimapOrientation::Horizontal, 100);
  EXPECT_FLOAT_EQ(layout.width, 27.5f);
  EXPECT_FLOAT_EQ(layout.height, 18.0f);
  EXPECT_FLOAT_EQ(layout.bgWidth, 27.5f);
  EXPECT_FLOAT_EQ(layout.bgHeight, 18.0f);
  // The background fills the container from its top-left, so the container and
  // background share one screen position (this is what was double-offset before).
  EXPECT_FLOAT_EQ(layout.bgX, (100.0f - 27.5f) * 0.5f);
  EXPECT_FLOAT_EQ(layout.bgY, 100.0f - 4.0f - 18.0f);
  EXPECT_FLOAT_EQ(layout.width, layout.bgWidth);
  EXPECT_FLOAT_EQ(layout.height, layout.bgHeight);
}

// The four positions anchor to their respective screen edges with padding.
TEST(MinimapLayout, PositionsAnchorToEdges) {
  const auto make = [](e_MinimapPosition position) {
    return ComputeMinimapLayout(100.0f, 100.0f, position, e_MinimapOrientation::Horizontal, 100);
  };
  const MinimapLayout bottom = make(e_MinimapPosition::Bottom);
  const MinimapLayout top = make(e_MinimapPosition::Top);
  const MinimapLayout left = make(e_MinimapPosition::Left);
  const MinimapLayout right = make(e_MinimapPosition::Right);

  // Bottom: centred horizontally, at the bottom (4% margin, matching the original).
  EXPECT_FLOAT_EQ(bottom.bgY + bottom.bgHeight, 96.0f);
  EXPECT_FLOAT_EQ(bottom.bgX + bottom.bgWidth * 0.5f, 50.0f);
  // Top: below the reserved clock/score band, centred horizontally.
  EXPECT_FLOAT_EQ(top.bgY, kRadarTopReserved);
  EXPECT_FLOAT_EQ(top.bgX + top.bgWidth * 0.5f, 50.0f);
  // Left: padded from the left edge.
  EXPECT_FLOAT_EQ(left.bgX, kRadarEdgePadding);
  // Right: padded from the right edge.
  EXPECT_FLOAT_EQ(right.bgX + right.bgWidth, 100.0f - kRadarEdgePadding);
  // Left and right are vertically centred in the available band and mirror each other.
  EXPECT_FLOAT_EQ(left.bgY, right.bgY);
  EXPECT_NEAR(left.bgX, 100.0f - (right.bgX + right.bgWidth), 0.05f);
}

// Larger sizes scale the minimap coherently as a unit (pitch and markers use the
// same scale), and every position/size/orientation stays fully on screen.
TEST(MinimapLayout, AllCombinationsStayOnScreenAndScale) {
  const e_MinimapPosition positions[] = {e_MinimapPosition::Bottom, e_MinimapPosition::Top,
                                         e_MinimapPosition::Left, e_MinimapPosition::Right};
  const e_MinimapOrientation orientations[] = {e_MinimapOrientation::Horizontal,
                                               e_MinimapOrientation::Vertical};
  const int sizes[] = {100, 150, 200, 250};
  for (e_MinimapPosition position : positions) {
    for (e_MinimapOrientation orientation : orientations) {
      float previousArea = 0.0f;
      for (int size : sizes) {
        const MinimapLayout layout =
            ComputeMinimapLayout(100.0f, 100.0f, position, orientation, size);
        ASSERT_GT(layout.width, 0.0f);
        ASSERT_GT(layout.height, 0.0f);
        // Anchored, not drifted: never negative, never past the screen.
        EXPECT_GE(layout.bgX, 0.0f);
        EXPECT_GE(layout.bgY, 0.0f);
        EXPECT_LE(layout.bgX + layout.bgWidth, 100.0f + 1e-3f);
        EXPECT_LE(layout.bgY + layout.bgHeight, 100.0f + 1e-3f);
        // Background fills the view (markers are positioned in view space).
        EXPECT_FLOAT_EQ(layout.bgWidth, layout.width);
        EXPECT_FLOAT_EQ(layout.bgHeight, layout.height);
        // Monotonic growth with size.
        const float area = layout.width * layout.height;
        EXPECT_GT(area, previousArea);
        previousArea = area;
      }
    }
  }
}

// Vertical orientation produces a portrait (taller than wide) minimap; horizontal
// produces a landscape one, at every size. These use the aspect-aware overload
// with a 16:9 window aspect (the game's kMenuAspectRatio) and assert the ON-SCREEN
// pixel aspect, which is what determines whether the pitch looks portrait or
// stretched: pixel aspect = (percent width / percent height) * window aspect.
namespace {
constexpr float kWindowAspect = 16.0f / 9.0f;
float OnScreenPixelAspect(const MinimapLayout& layout) {
  return (layout.width / layout.height) * kWindowAspect;
}
}  // namespace

TEST(MinimapLayout, OrientationControlsAspect) {
  for (int size : {100, 150, 200, 250}) {
    const MinimapLayout horizontal =
        ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                             e_MinimapOrientation::Horizontal, size, kWindowAspect);
    const MinimapLayout vertical =
        ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                             e_MinimapOrientation::Vertical, size, kWindowAspect);
    // On screen, horizontal is wider than tall and vertical is taller than wide.
    EXPECT_GT(OnScreenPixelAspect(horizontal), 1.0f);
    EXPECT_LT(OnScreenPixelAspect(vertical), 1.0f);
  }
}

// The vertical minimap's container must render with the rotated texture's PORTRAIT
// proportions ON SCREEN. A percent-space portrait box is not enough: the GUI scales
// width by canvas width and height by canvas height, so without an aspect
// correction a percent-portrait box renders landscape-wide (the "too wide, too
// short" bug). The layout must divide widths by the window aspect so the on-screen
// pixel ratio is 360/550.
TEST(MinimapLayout, VerticalContainerUsesRotatedAspect) {
  const MinimapLayout horizontal =
      ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                           e_MinimapOrientation::Horizontal, 100, kWindowAspect);
  const MinimapLayout vertical =
      ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                           e_MinimapOrientation::Vertical, 100, kWindowAspect);
  EXPECT_FLOAT_EQ(vertical.height, horizontal.height);  // both 18% tall
  EXPECT_NEAR(OnScreenPixelAspect(vertical), 360.0f / 550.0f, 0.001f);
  EXPECT_LT(OnScreenPixelAspect(vertical), 1.0f);  // genuinely portrait on screen
  // Horizontal is unchanged and stays landscape on screen.
  EXPECT_NEAR(OnScreenPixelAspect(horizontal), 550.0f / 360.0f, 0.001f);
}

// The vertical destination rectangle must have the aspect ratio of the ROTATED
// texture ON SCREEN, stated in the source texture's own measured pixel dimensions
// (1100x720 landscape -> 720x1100 after a 90-degree rotation). The expected ratio
// is derived from the source texture's width/height (not an implementation
// constant) and compared against the on-screen pixel aspect, so it fails if the
// vertical box ever renders landscape-wide (the "too wide, too short" symptom).
TEST(MinimapLayout, VerticalBoxMatchesRotatedTextureAspectRatio) {
  // Measured source texture dimensions of radar.png.
  const float kTexW = 1100.0f;  // landscape width (the pitch's long axis)
  const float kTexH = 720.0f;   // landscape height (the pitch's short axis)
  // A 90-degree rotation swaps the effective width and height.
  const float kRotatedW = kTexH;
  const float kRotatedH = kTexW;
  const float kRotatedAspect = kRotatedW / kRotatedH;  // 720/1100 = 0.6545 (portrait)

  for (int size : {100, 150, 200, 250}) {
    const MinimapLayout vertical =
        ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                             e_MinimapOrientation::Vertical, size, kWindowAspect);
    // The ON-SCREEN width/height must equal the rotated texture's width/height.
    EXPECT_NEAR(OnScreenPixelAspect(vertical), kRotatedAspect, 0.001f)
        << "vertical on-screen aspect at " << size << "%";
    // Portrait: the vertical destination is taller than it is wide on screen.
    EXPECT_LT(OnScreenPixelAspect(vertical), 1.0f)
        << "vertical box must be portrait on screen at " << size << "%";
    // The background (not just the container) carries the same rotated aspect.
    EXPECT_NEAR((vertical.bgWidth / vertical.bgHeight) * kWindowAspect, kRotatedAspect, 0.001f);
  }

  // Horizontal must keep the landscape ratio ON SCREEN (the unrotated texture's
  // ratio), i.e. the reciprocal of the vertical one -- confirming the two are true
  // 90-degree rotations of each other and horizontal is left unchanged.
  const MinimapLayout horizontal =
      ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                           e_MinimapOrientation::Horizontal, 100, kWindowAspect);
  const MinimapLayout vertical =
      ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom,
                           e_MinimapOrientation::Vertical, 100, kWindowAspect);
  EXPECT_NEAR(OnScreenPixelAspect(horizontal), kTexW / kTexH, 0.001f);
  EXPECT_NEAR(OnScreenPixelAspect(horizontal) * OnScreenPixelAspect(vertical), 1.0f, 0.001f);
}

// Each position keeps the full container anchored to its selected edge at every
// size and orientation, so a large minimap grows inward from its edge rather than
// drifting or detaching the background from the markers.
TEST(MinimapLayout, ContainerStaysAnchoredAcrossSizes) {
  const e_MinimapOrientation orientations[] = {e_MinimapOrientation::Horizontal,
                                               e_MinimapOrientation::Vertical};
  for (e_MinimapOrientation orientation : orientations) {
    for (int size : {100, 150, 200, 250}) {
      const MinimapLayout bottom =
          ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Bottom, orientation, size);
      const MinimapLayout top =
          ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Top, orientation, size);
      const MinimapLayout left =
          ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Left, orientation, size);
      const MinimapLayout right =
          ComputeMinimapLayout(100.0f, 100.0f, e_MinimapPosition::Right, orientation, size);

      // Bottom: bottom edge pinned to the bottom margin, horizontally centred.
      EXPECT_FLOAT_EQ(bottom.bgY + bottom.height, 100.0f - kRadarBottomReserved);
      EXPECT_FLOAT_EQ(bottom.bgX + bottom.width * 0.5f, 50.0f);
      // Top: top edge pinned just below the clock/score band, horizontally centred.
      EXPECT_FLOAT_EQ(top.bgY, kRadarTopReserved);
      EXPECT_FLOAT_EQ(top.bgX + top.width * 0.5f, 50.0f);
      // Left/Right: outer edge pinned to the side padding, vertically centred.
      EXPECT_FLOAT_EQ(left.bgX, kRadarEdgePadding);
      EXPECT_FLOAT_EQ(right.bgX + right.width, 100.0f - kRadarEdgePadding);
      EXPECT_FLOAT_EQ(left.bgY, right.bgY);

      // The background fills the container from its own top-left (in the radar the
      // background is a child at (0,0)), so container and background share one
      // geometry and markers mapped within [0,1] of the container land on the pitch.
      for (const MinimapLayout* layout : {&bottom, &top, &left, &right}) {
        EXPECT_FLOAT_EQ(layout->width, layout->bgWidth);
        EXPECT_FLOAT_EQ(layout->height, layout->bgHeight);
        // Fully on screen.
        EXPECT_GE(layout->bgX, 0.0f);
        EXPECT_GE(layout->bgY, 0.0f);
        EXPECT_LE(layout->bgX + layout->width, 100.0f + 1e-3f);
        EXPECT_LE(layout->bgY + layout->height, 100.0f + 1e-3f);
      }
    }
  }
}

// --- configuration & sanitization -------------------------------------------

// With no keys stored, everything resolves to the historical default.
TEST(MinimapConfig, MissingKeysDefaultToHistoricalValues) {
  Properties config;
  EXPECT_EQ(SanitizeMinimapPosition(config.Get(kMinimapPositionKey, std::string(""))),
            e_Default_MinimapPosition);
  EXPECT_EQ(SanitizeMinimapSize(config.GetInt(kMinimapSizeKey, _default_MinimapSize)), 100);
  EXPECT_EQ(SanitizeMinimapOrientation(config.Get(kMinimapOrientationKey, std::string(""))),
            e_Default_MinimapOrientation);
  // A user with no saved highlight value keeps the historical behaviour (On).
  EXPECT_EQ(SanitizeMinimapHighlightMode(config.Get(kMinimapHighlightActiveKey, std::string(""))),
            e_Default_MinimapHighlightMode);
  EXPECT_EQ(e_Default_MinimapHighlightMode, e_MinimapHighlightMode::On);
}

// Every highlight mode round-trips through its stable serialized name.
TEST(MinimapConfig, HighlightModeRoundTrip) {
  const e_MinimapHighlightMode modes[] = {e_MinimapHighlightMode::Off, e_MinimapHighlightMode::On,
                                          e_MinimapHighlightMode::OnExceptCpu};
  for (e_MinimapHighlightMode mode : modes) {
    Properties config;
    config.Set(kMinimapHighlightActiveKey, std::string(MinimapHighlightModeName(mode)));
    EXPECT_EQ(SanitizeMinimapHighlightMode(config.Get(kMinimapHighlightActiveKey, std::string(""))),
              mode);
  }
}

// The highlight setting is stored independently of the other minimap settings:
// writing it never disturbs them and vice versa.
TEST(MinimapConfig, HighlightSettingIndependent) {
  Properties config;
  config.Set(kMinimapPositionKey, std::string("top"));
  config.SetInt(kMinimapSizeKey, 250);
  config.Set(kMinimapOrientationKey, std::string("vertical"));
  config.Set(kMinimapHighlightActiveKey, std::string("on_except_cpu"));

  // Changing the highlight mode leaves the other three untouched.
  config.Set(kMinimapHighlightActiveKey, std::string("off"));
  EXPECT_EQ(config.Get(kMinimapPositionKey), std::string("top"));
  EXPECT_EQ(config.GetInt(kMinimapSizeKey, _default_MinimapSize), 250);
  EXPECT_EQ(config.Get(kMinimapOrientationKey), std::string("vertical"));
  EXPECT_EQ(SanitizeMinimapHighlightMode(config.Get(kMinimapHighlightActiveKey, std::string(""))),
            e_MinimapHighlightMode::Off);

  // Changing another setting leaves the highlight mode untouched.
  config.SetInt(kMinimapSizeKey, 150);
  EXPECT_EQ(SanitizeMinimapHighlightMode(config.Get(kMinimapHighlightActiveKey, std::string(""))),
            e_MinimapHighlightMode::Off);
}

// Every supported position and orientation round-trips through its stable name.
TEST(MinimapConfig, PositionAndOrientationRoundTrip) {
  const e_MinimapPosition positions[] = {e_MinimapPosition::Bottom, e_MinimapPosition::Top,
                                         e_MinimapPosition::Left, e_MinimapPosition::Right};
  for (e_MinimapPosition position : positions) {
    Properties config;
    config.Set(kMinimapPositionKey, std::string(MinimapPositionName(position)));
    EXPECT_EQ(SanitizeMinimapPosition(config.Get(kMinimapPositionKey, std::string(""))), position);
  }
  const e_MinimapOrientation orientations[] = {e_MinimapOrientation::Horizontal,
                                               e_MinimapOrientation::Vertical};
  for (e_MinimapOrientation orientation : orientations) {
    Properties config;
    config.Set(kMinimapOrientationKey, std::string(MinimapOrientationName(orientation)));
    EXPECT_EQ(SanitizeMinimapOrientation(config.Get(kMinimapOrientationKey, std::string(""))),
              orientation);
  }
}

// Every supported size round-trips and maps to the expected scale.
TEST(MinimapConfig, SizeRoundTripsAndScales) {
  for (int i = 0; i < kMinimapSizeCount; i++) {
    const int percent = MinimapSizes()[i];
    Properties config;
    config.SetInt(kMinimapSizeKey, percent);
    EXPECT_EQ(SanitizeMinimapSize(config.GetInt(kMinimapSizeKey, _default_MinimapSize)), percent);
    EXPECT_FLOAT_EQ(MinimapScale(percent), percent / 100.0f);
  }
  EXPECT_FLOAT_EQ(MinimapScale(100), 1.0f);
}

// Malformed and out-of-range stored values fall back safely rather than
// producing an undefined position, orientation or size.
TEST(MinimapConfig, MalformedValuesFallBackSafely) {
  EXPECT_EQ(SanitizeMinimapPosition(std::string("diagonal")), e_MinimapPosition::Bottom);
  EXPECT_EQ(SanitizeMinimapPosition(std::string("")), e_MinimapPosition::Bottom);
  EXPECT_EQ(SanitizeMinimapOrientation(std::string("diagonal")), e_MinimapOrientation::Horizontal);
  EXPECT_EQ(SanitizeMinimapOrientation(std::string("")), e_MinimapOrientation::Horizontal);
  // Out-of-range sizes snap to the nearest supported size instead of vanishing.
  EXPECT_EQ(SanitizeMinimapSize(0), 100);
  EXPECT_EQ(SanitizeMinimapSize(-50), 100);
  EXPECT_EQ(SanitizeMinimapSize(120), 100);
  EXPECT_EQ(SanitizeMinimapSize(130), 150);
  EXPECT_EQ(SanitizeMinimapSize(999), 250);
  // Non-numeric stored sizes read back as 0 through Properties and snap to 100%.
  Properties garbage;
  garbage.Set(kMinimapSizeKey, "not_a_number");
  EXPECT_EQ(SanitizeMinimapSize(garbage.GetInt(kMinimapSizeKey, _default_MinimapSize)), 100);
}

// The three settings are stored independently: writing one never disturbs the
// other two.
TEST(MinimapConfig, ThreeSettingsIndependent) {
  Properties config;
  config.Set(kMinimapPositionKey, std::string("top"));
  config.SetInt(kMinimapSizeKey, 250);
  config.Set(kMinimapOrientationKey, std::string("vertical"));

  config.Set(kMinimapPositionKey, std::string("left"));
  EXPECT_EQ(config.GetInt(kMinimapSizeKey, _default_MinimapSize), 250);
  EXPECT_EQ(config.Get(kMinimapOrientationKey), std::string("vertical"));

  config.SetInt(kMinimapSizeKey, 150);
  EXPECT_EQ(config.Get(kMinimapPositionKey), std::string("left"));
  EXPECT_EQ(config.Get(kMinimapOrientationKey), std::string("vertical"));
}

// Changing the camera preset or perspective must never modify the minimap
// settings, matching how the menu persists them under separate keys.
TEST(MinimapConfig, IndependentOfCameraPresetAndPerspective) {
  Properties config;
  config.Set(kMinimapPositionKey, std::string("right"));
  config.SetInt(kMinimapSizeKey, 200);
  config.Set(kMinimapOrientationKey, std::string("vertical"));
  config.SetInt("camera_perspective", (int)e_CameraPerspective_Broadcast);
  config.Set("camera_preset", std::string("Broadcast Standard"));

  config.SetInt("camera_perspective", (int)e_CameraPerspective_Vertical);
  config.Set("camera_preset", std::string("Vertical High"));

  EXPECT_EQ(SanitizeMinimapPosition(config.Get(kMinimapPositionKey, std::string(""))),
            e_MinimapPosition::Right);
  EXPECT_EQ(SanitizeMinimapSize(config.GetInt(kMinimapSizeKey, _default_MinimapSize)), 200);
  EXPECT_EQ(SanitizeMinimapOrientation(config.Get(kMinimapOrientationKey, std::string(""))),
            e_MinimapOrientation::Vertical);
}

// --- pause-menu minimap toggle ----------------------------------------------
//
// The "Pause menu minimap" setting only decides whether the in-game pause menu
// builds its embedded Gui2Radar preview. It must default to On (preserving the
// behaviour existing users already have), honour an explicit Off, fall back safely
// on a malformed value, and stay fully independent of the four HUD presentation
// settings (which govern the on-pitch radar, never the pause preview).

// With no key stored (an existing user's config) the pause minimap is enabled,
// reproducing the current behaviour.
TEST(MinimapPauseMenu, DefaultsToOnWhenAbsent) {
  Properties config;
  EXPECT_TRUE(ResolveMinimapPauseMenu(&config));
  // The stored default constant agrees.
  EXPECT_TRUE(kDefault_MinimapPauseMenu);
  // A null config (no configuration at all) also defaults to On.
  EXPECT_TRUE(ResolveMinimapPauseMenu(nullptr));
}

// An explicit Off is respected, and On round-trips.
TEST(MinimapPauseMenu, ExplicitOffAndOnRoundTrip) {
  Properties config;
  config.SetBool(kMinimapPauseMenuKey, false);
  EXPECT_FALSE(ResolveMinimapPauseMenu(&config));

  config.SetBool(kMinimapPauseMenuKey, true);
  EXPECT_TRUE(ResolveMinimapPauseMenu(&config));
}

// The toggle is stored independently of the four HUD presentation settings:
// writing it never disturbs them, and changing a presentation setting never
// disturbs it.
TEST(MinimapPauseMenu, IndependentOfHudPresentationSettings) {
  Properties config;
  config.Set(kMinimapPositionKey, std::string("top"));
  config.SetInt(kMinimapSizeKey, 250);
  config.Set(kMinimapOrientationKey, std::string("vertical"));
  config.Set(kMinimapHighlightActiveKey, std::string("on_except_cpu"));
  config.SetBool(kMinimapPauseMenuKey, false);

  // Turning the pause minimap Off leaves every HUD presentation setting untouched.
  const MinimapPresentation hud = ResolveMinimapPresentation(&config);
  EXPECT_EQ(hud.position, e_MinimapPosition::Top);
  EXPECT_EQ(hud.sizePercent, 250);
  EXPECT_EQ(hud.orientation, e_MinimapOrientation::Vertical);
  EXPECT_EQ(hud.highlightMode, e_MinimapHighlightMode::OnExceptCpu);

  // Changing a HUD presentation setting leaves the pause toggle untouched (still Off).
  config.SetInt(kMinimapSizeKey, 100);
  config.Set(kMinimapPositionKey, std::string("bottom"));
  EXPECT_FALSE(ResolveMinimapPauseMenu(&config));
}

// The regular HUD minimap remains independent of this setting: disabling the pause
// minimap must not change the HUD radar's resolved presentation in any way.
TEST(MinimapPauseMenu, HudMinimapUnaffectedByPauseToggle) {
  Properties withPause;
  withPause.Set(kMinimapPositionKey, std::string("left"));
  withPause.SetInt(kMinimapSizeKey, 200);
  withPause.Set(kMinimapOrientationKey, std::string("vertical"));
  withPause.Set(kMinimapHighlightActiveKey, std::string("on"));
  withPause.SetBool(kMinimapPauseMenuKey, true);

  Properties withoutPause;
  withoutPause.Set(kMinimapPositionKey, std::string("left"));
  withoutPause.SetInt(kMinimapSizeKey, 200);
  withoutPause.Set(kMinimapOrientationKey, std::string("vertical"));
  withoutPause.Set(kMinimapHighlightActiveKey, std::string("on"));
  withoutPause.SetBool(kMinimapPauseMenuKey, false);

  // Identical HUD presentation regardless of the pause-menu toggle.
  const MinimapPresentation a = ResolveMinimapPresentation(&withPause);
  const MinimapPresentation b = ResolveMinimapPresentation(&withoutPause);
  EXPECT_EQ(a.position, b.position);
  EXPECT_EQ(a.sizePercent, b.sizePercent);
  EXPECT_EQ(a.orientation, b.orientation);
  EXPECT_EQ(a.highlightMode, b.highlightMode);
}

}  // namespace

// --- embedded minimap geometry (ComputeMinimapRectGeometry) ------------------
//
// The pause menu embeds a second minimap in the statistics column instead of
// anchoring one to a screen edge. It must reuse the HUD minimap's sizing so a
// given size setting renders the same on-screen box, keep the background and every
// marker inside the rectangle it is handed, and follow the configured orientation.

namespace {

const int kPauseRectW = 550;
const int kPauseRectH = 376;
const int kPauseWindowH = 1080;

// After centring, the box is translated right by one third of its rendered width
// and down by one quarter of its rendered height (the pause-menu pan that clears
// the navigation column and the statistics rows). The translation uses the FINAL
// FITTED dimensions, so it is asserted against the actual rendered pitch size, and
// it is applied identically in both orientations. Because of the pan the box
// intentionally extends past the right/bottom of the embedded rectangle (reported,
// not silently clipped); the test pins the exact offset rather than assuming the
// box stays inside the rect.
TEST(MinimapRectGeometry, BackgroundIsCentredThenPannedByRenderedPitchFraction) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    const MinimapScreenGeometry geom =
        ComputeMinimapRectGeometry(kPauseRectW, kPauseRectH, kPauseWindowH, orientation, 200);
    EXPECT_GT(geom.BackgroundW, 0.0f);
    EXPECT_GT(geom.BackgroundH, 0.0f);
    // Centring, then the exact 1/3-width and 1/4-height pan.
    const float centreX = (float(kPauseRectW) - geom.BackgroundW) * 0.5f;
    const float centreY = (float(kPauseRectH) - geom.BackgroundH) * 0.5f;
    EXPECT_NEAR(geom.BackgroundX, centreX + geom.BackgroundW / 3.0f, 0.01f) << "X pan";
    EXPECT_NEAR(geom.BackgroundY, centreY + geom.BackgroundH / 4.0f, 0.01f) << "Y pan";
    // The pan pushes the box past the constrained axis of the rectangle: the
    // width-limited Horizontal box clears the right edge, the height-limited
    // Vertical box clears the bottom edge. Pin the overflow on that axis.
    if (orientation == e_MinimapOrientation::Horizontal)
      EXPECT_GT(geom.BackgroundX + geom.BackgroundW, float(kPauseRectW))
          << "pan should clear the embedded rectangle's right edge";
    else
      EXPECT_GT(geom.BackgroundY + geom.BackgroundH, float(kPauseRectH))
          << "pan should clear the embedded rectangle's bottom edge";
  }
}

// Markers are placed through the same geometry as the background, so a marker on
// a pitch boundary lands exactly where the HUD minimap puts it, and it moves with
// the background when the pause-menu pan is applied. Its centre stays inside the
// (panned) background -- the visual unit -- so background and markers stay aligned
// and no marker is separated from the pitch. The sprite is drawn centred on that
// point and so overhangs by at most its own radius, exactly as the on-pitch
// minimap's markers overhang the pitch markings into the background's margin.
TEST(MinimapRectGeometry, BoundaryMarkersStayAlignedWithPannedBackground) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    const MinimapScreenGeometry geom =
        ComputeMinimapRectGeometry(kPauseRectW, kPauseRectH, kPauseWindowH, orientation, 200);
    struct Edge {
      float wx, wy;
    };
    const Edge edges[] = {
        {kPitchHalfW, 0.0f},
        {-kPitchHalfW, 0.0f},
        {0.0f, kPitchHalfH},
        {0.0f, -kPitchHalfH},
    };
    for (const Edge& e : edges) {
      float sx = 0.0f, sy = 0.0f;
      geom.WorldToScreenPixels(e.wx, e.wy, orientation, sx, sy);
      // The marker centre stays within the panned background (the visual unit),
      // so it moved together with the pitch and stays on the rendered markings.
      EXPECT_GE(sx, geom.BackgroundX - 0.5f) << "marker centre left of background";
      EXPECT_LE(sx, geom.BackgroundX + geom.BackgroundW + 0.5f)
          << "marker centre right of background";
      EXPECT_GE(sy, geom.BackgroundY - 0.5f) << "marker centre above background";
      EXPECT_LE(sy, geom.BackgroundY + geom.BackgroundH + 0.5f) << "marker centre below background";
    }
    // The whole unit (background + markers) is shifted right/down by exactly the
    // rendered pitch's 1/3 width and 1/4 height from its centred position, so the
    // background and every marker share one translation.
    const float centreX = (float(kPauseRectW) - geom.BackgroundW) * 0.5f;
    const float centreY = (float(kPauseRectH) - geom.BackgroundH) * 0.5f;
    float centreGoalX = 0.0f, centreGoalY = 0.0f;
    geom.WorldToScreenPixels(0.0f, 0.0f, orientation, centreGoalX, centreGoalY);
    EXPECT_NEAR(centreGoalX, centreX + geom.BackgroundW / 3.0f + geom.BackgroundW * 0.5f, 0.5f);
    EXPECT_NEAR(centreGoalY, centreY + geom.BackgroundH / 4.0f + geom.BackgroundH * 0.5f, 0.5f);
  }
}

// A keeper standing behind the goal line maps into the background's margin rather
// than vanishing outside the embedded rectangle.
TEST(MinimapRectGeometry, KeeperBehindGoalLineStaysInsideEmbeddedRect) {
  const MinimapScreenGeometry geom = ComputeMinimapRectGeometry(
      kPauseRectW, kPauseRectH, kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  float sx = 0.0f, sy = 0.0f;
  geom.WorldToScreenPixels(kPitchHalfW + 2.0f, 0.0f, e_MinimapOrientation::Horizontal, sx, sy);
  EXPECT_GE(sx, geom.BackgroundX);
  EXPECT_LE(sx, geom.BackgroundX + geom.BackgroundW);
  EXPECT_GE(sy, geom.BackgroundY);
  EXPECT_LE(sy, geom.BackgroundY + geom.BackgroundH);
}

// The embedded minimap reuses the HUD minimap's sizing: at the same size setting
// and window height the box dimensions match the edge-anchored minimap exactly, so
// 200% really renders twice the base on-screen size.
TEST(MinimapRectGeometry, MatchesHudMinimapSizingAtSameScale) {
  for (int size : {100, 150, 200, 250}) {
    for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
      const MinimapScreenGeometry hud = ComputeMinimapScreenGeometry(
          1920, kPauseWindowH, e_MinimapPosition::Bottom, orientation, size);
      // A container generously larger than the box applies no fitting, so the
      // embedded box must equal the HUD box.
      const MinimapScreenGeometry embedded =
          ComputeMinimapRectGeometry(1920, kPauseWindowH, kPauseWindowH, orientation, size);
      EXPECT_NEAR(embedded.BackgroundW, hud.BackgroundW, 0.01f)
          << "size " << size << " width mismatch";
      EXPECT_NEAR(embedded.BackgroundH, hud.BackgroundH, 0.01f)
          << "size " << size << " height mismatch";
    }
  }
}

// The fixed pause-menu scale is 200%, so in a container large enough to hold the
// requested box without fitting, the preview renders exactly twice the linear size
// of the 100% on-pitch box -- background and every marker diameter alike --
// independent of whatever the user's minimap-size setting is: the caller overrides
// the size on the resolved settings, so the stored value is irrelevant.
TEST(MinimapRectGeometry, FixedPauseScaleIsTwiceBaseSize) {
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    // A 1920-wide container swallows the 200% Horizontal box (594px) and the 200%
    // Vertical box (594px tall fits 1080), so no fitting is applied here.
    const MinimapScreenGeometry base =
        ComputeMinimapRectGeometry(1920, kPauseWindowH, kPauseWindowH, orientation, 100);
    const MinimapScreenGeometry pause =
        ComputeMinimapRectGeometry(1920, kPauseWindowH, kPauseWindowH, orientation, 200);
    EXPECT_NEAR(pause.BackgroundW, base.BackgroundW * 2.0f, 0.01f) << "width";
    EXPECT_NEAR(pause.BackgroundH, base.BackgroundH * 2.0f, 0.01f) << "height";
    // Every marker diameter doubles with the pitch.
    EXPECT_NEAR(pause.AvatarSizePx, base.AvatarSizePx * 2.0f, 0.01f) << "avatar";
    EXPECT_NEAR(pause.BallSizePx, base.BallSizePx * 2.0f, 0.01f) << "ball";
  }
}

// Orientation follows the configured setting: the embedded box swaps which axis is
// long (the rotated twin of the other orientation, before fitting), and the far
// goal (+x) projects to the top when Vertical but to the right when Horizontal.
TEST(MinimapRectGeometry, OrientationFollowsConfiguredSetting) {
  const auto horizontalBox = MinimapBoxSize(kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  const auto verticalBox = MinimapBoxSize(kPauseWindowH, e_MinimapOrientation::Vertical, 200);
  EXPECT_FLOAT_EQ(horizontalBox.first, verticalBox.second);
  EXPECT_FLOAT_EQ(horizontalBox.second, verticalBox.first);

  const MinimapScreenGeometry horizontal = ComputeMinimapRectGeometry(
      kPauseRectW, kPauseRectH, kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  const MinimapScreenGeometry vertical = ComputeMinimapRectGeometry(
      kPauseRectW, kPauseRectH, kPauseWindowH, e_MinimapOrientation::Vertical, 200);
  // Each orientation keeps the texture's proportions and fits inside the
  // container; here the rectangle is large enough that neither is clipped.
  EXPECT_LE(horizontal.BackgroundW, float(kPauseRectW));
  EXPECT_LE(horizontal.BackgroundH, float(kPauseRectH));
  EXPECT_LE(vertical.BackgroundW, float(kPauseRectW));
  EXPECT_LE(vertical.BackgroundH, float(kPauseRectH));

  float sx = 0.0f, sy = 0.0f;
  vertical.WorldToScreenPixels(kPitchHalfW, 0.0f, e_MinimapOrientation::Vertical, sx, sy);
  EXPECT_LT(sy, vertical.BackgroundY + vertical.BackgroundH * 0.5f);  // far goal at the top
  horizontal.WorldToScreenPixels(kPitchHalfW, 0.0f, e_MinimapOrientation::Horizontal, sx, sy);
  EXPECT_GT(sx, horizontal.BackgroundX + horizontal.BackgroundW * 0.5f);  // far goal at the right
}

// A container smaller than the desired box uniformly shrinks it to fit rather than
// overflowing, and a larger one centres the box without scaling it up.
TEST(MinimapRectGeometry, SmallContainerShrinksLargeContainerCentres) {
  const auto raw = MinimapBoxSize(kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  // The container is narrower than the desired box, so the fit is width-limited:
  // the box keeps the texture's proportions and is centred in the taller axis,
  // then panned by its own 1/3 width and 1/4 height.
  const MinimapScreenGeometry small =
      ComputeMinimapRectGeometry(200, 400, kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  EXPECT_NEAR(small.BackgroundW, 200.0f, 0.01f);
  EXPECT_NEAR(small.BackgroundH, 200.0f * raw.second / raw.first, 0.01f);
  EXPECT_NEAR(small.BackgroundX, (200.0f - small.BackgroundW) * 0.5f + small.BackgroundW / 3.0f,
              0.01f);
  EXPECT_NEAR(small.BackgroundY, (400.0f - small.BackgroundH) * 0.5f + small.BackgroundH / 4.0f,
              0.01f);

  const MinimapScreenGeometry large =
      ComputeMinimapRectGeometry(4000, 2000, kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  EXPECT_NEAR(large.BackgroundW, raw.first, 0.01f);
  EXPECT_NEAR(large.BackgroundH, raw.second, 0.01f);
  EXPECT_NEAR(large.BackgroundX, (4000.0f - raw.first) * 0.5f + raw.first / 3.0f, 0.01f);
  EXPECT_NEAR(large.BackgroundY, (2000.0f - raw.second) * 0.5f + raw.second / 4.0f, 0.01f);
}

// Degenerate containers produce an empty geometry rather than a divide-by-zero.
TEST(MinimapRectGeometry, DegenerateRectYieldsEmptyGeometry) {
  const MinimapScreenGeometry zero =
      ComputeMinimapRectGeometry(0, 100, kPauseWindowH, e_MinimapOrientation::Horizontal, 200);
  EXPECT_FLOAT_EQ(zero.BackgroundW, 0.0f);
  EXPECT_FLOAT_EQ(zero.BackgroundH, 0.0f);
}

// The real pause-menu rectangle (the statistics column below the stats grid) is
// ~584x~444 canvas pixels. The fixed 200% request is larger than that on the
// pitch's long axis, so ComputeMinimapRectGeometry uniformly shrinks the box to
// fit the column, then pans it right by 1/3 and down by 1/4 of its rendered size.
// The pan pushes the box past the column's right edge (that is the point: it
// clears the navigation column to the left), but the whole unit still stays inside
// the larger pause-menu frame. This test pins the exact pan and the resulting
// bounds rather than assuming the box stays inside the column.
TEST(MinimapRectGeometry, PauseColumnPansFixedScaleWithinFrame) {
  // Pause-menu frame is 80x84 percent of a 1920x1080 canvas; the minimap column is
  // its right 38 percent starting at frame x=40, i.e. ~584x~444 canvas pixels.
  const int frameW = int(1920 * 0.80f);
  const int frameH = int(1080 * 0.84f);
  const int rectW = int(frameW * 0.38f);
  const int rectH = int(frameH * 0.49f);
  for (auto orientation : {e_MinimapOrientation::Horizontal, e_MinimapOrientation::Vertical}) {
    const MinimapScreenGeometry embedded =
        ComputeMinimapRectGeometry(rectW, rectH, 1080, orientation, 200);
    // The box is centred then panned by its own 1/3 width and 1/4 height.
    const float centreX = (float(rectW) - embedded.BackgroundW) * 0.5f;
    const float centreY = (float(rectH) - embedded.BackgroundH) * 0.5f;
    EXPECT_NEAR(embedded.BackgroundX, centreX + embedded.BackgroundW / 3.0f, 0.01f);
    EXPECT_NEAR(embedded.BackgroundY, centreY + embedded.BackgroundH / 4.0f, 0.01f);
    // The pan clears the constrained axis of the embedded column: the
    // width-limited Horizontal box clears the right edge, the height-limited
    // Vertical box clears the bottom edge.
    if (orientation == e_MinimapOrientation::Horizontal)
      EXPECT_GT(embedded.BackgroundX + embedded.BackgroundW, float(rectW));
    else
      EXPECT_GT(embedded.BackgroundY + embedded.BackgroundH, float(rectH));
    // The whole unit still fits inside the larger pause-menu frame (the frame is
    // wider and taller than the column the minimap is allocated within).
    EXPECT_LE(embedded.BackgroundX + embedded.BackgroundW, float(frameW));
    EXPECT_LE(embedded.BackgroundY + embedded.BackgroundH, float(frameH));
    // It is still larger than the 100% box would be in the same column.
    const MinimapScreenGeometry base =
        ComputeMinimapRectGeometry(rectW, rectH, 1080, orientation, 100);
    EXPECT_GT(embedded.BackgroundW, base.BackgroundW);
    EXPECT_GT(embedded.BackgroundH, base.BackgroundH);
  }
}

// ResolveMinimapPresentation reads the same four settings every minimap shares,
// and overriding the pause menu's fixed size never touches the stored value.
TEST(MinimapConfig, PresentationResolverReadsSharedSettings) {
  Properties config;
  config.Set(kMinimapPositionKey, std::string("top"));
  config.SetInt(kMinimapSizeKey, 250);
  config.Set(kMinimapOrientationKey, std::string("vertical"));
  config.Set(kMinimapHighlightActiveKey, std::string("off"));

  const MinimapPresentation settings = ResolveMinimapPresentation(&config);
  EXPECT_EQ(settings.position, e_MinimapPosition::Top);
  EXPECT_EQ(settings.sizePercent, 250);
  EXPECT_EQ(settings.orientation, e_MinimapOrientation::Vertical);
  EXPECT_EQ(settings.highlightMode, e_MinimapHighlightMode::Off);

  // Malformed values fall back to the historical defaults.
  Properties corrupt;
  corrupt.Set(kMinimapPositionKey, std::string("sideways"));
  corrupt.Set(kMinimapOrientationKey, std::string("diagonal"));
  corrupt.Set(kMinimapHighlightActiveKey, std::string("maybe"));
  const MinimapPresentation fallback = ResolveMinimapPresentation(&corrupt);
  EXPECT_EQ(fallback.position, e_Default_MinimapPosition);
  EXPECT_EQ(fallback.sizePercent, _default_MinimapSize);
  EXPECT_EQ(fallback.orientation, e_Default_MinimapOrientation);
  EXPECT_EQ(fallback.highlightMode, e_Default_MinimapHighlightMode);

  // A missing size key defaults to 100% rather than inheriting anything else.
  Properties minimal;
  minimal.Set(kMinimapOrientationKey, std::string("horizontal"));
  const MinimapPresentation partial = ResolveMinimapPresentation(&minimal);
  EXPECT_EQ(partial.sizePercent, _default_MinimapSize);

  // Overriding the size for the pause preview leaves the stored setting intact.
  MinimapPresentation preview = ResolveMinimapPresentation(&config);
  preview.sizePercent = 200;
  EXPECT_EQ(preview.sizePercent, 200);
  EXPECT_EQ(config.GetInt(kMinimapSizeKey, 0), 250);
  EXPECT_EQ(ResolveMinimapPresentation(&config).sizePercent, 250);
}

// A null configuration falls back to every default rather than crashing.
TEST(MinimapConfig, PresentationResolverHandlesNullConfig) {
  const MinimapPresentation settings = ResolveMinimapPresentation(nullptr);
  EXPECT_EQ(settings.position, e_Default_MinimapPosition);
  EXPECT_EQ(settings.sizePercent, _default_MinimapSize);
  EXPECT_EQ(settings.orientation, e_Default_MinimapOrientation);
  EXPECT_EQ(settings.highlightMode, e_Default_MinimapHighlightMode);
}

}  // namespace
