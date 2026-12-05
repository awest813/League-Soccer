#ifndef _HPP_MENU_INGAME_MINIMAPSETTINGS
#define _HPP_MENU_INGAME_MINIMAPSETTINGS

#include <algorithm>
#include <cmath>
#include <string>

#include "gamedefines.hpp"

namespace blunted {

// Minimap ("radar") presentation settings. These three settings are edited on
// the shared Camera & HUD page and persisted independently of every camera
// setting: the camera perspective must never rewrite them and changing one must
// never disturb the other two. Defaults reproduce the historical minimap exactly
// (bottom-centre, 100%, horizontal/Broadcast orientation).

// Which screen edge the minimap is anchored to.
enum class e_MinimapPosition {
  Bottom = 0,
  Top,
  Left,
  Right
};

// Orientation of the pitch representation and of the player/ball markers.
// Horizontal follows the Broadcast-camera convention (long axis left-right,
// goals at the left/right ends); Vertical follows the Vertical-camera
// convention (long axis bottom-to-top, goals at the bottom/top ends). The
// setting is independent of the active camera perspective.
enum class e_MinimapOrientation {
  Horizontal = 0,
  Vertical
};

// How the minimap highlights active players (those with a visible above-player
// name indicator). Off disables the yellow ring entirely; On reproduces the
// historical behaviour of highlighting every active player; OnExceptCpu keeps the
// yellow ring for human-controlled active players but suppresses it for the
// CPU-controlled designated active player (the CPU opponent's "selected" player).
enum class e_MinimapHighlightMode {
  Off = 0,
  On,
  OnExceptCpu
};

const e_MinimapPosition e_Default_MinimapPosition = e_MinimapPosition::Bottom;
const int _default_MinimapSize = 100;
const e_MinimapOrientation e_Default_MinimapOrientation = e_MinimapOrientation::Horizontal;
const e_MinimapHighlightMode e_Default_MinimapHighlightMode = e_MinimapHighlightMode::On;

// --- configuration keys -----------------------------------------------------

// Keys follow the snake_case convention used by every other persisted setting.
inline const char* const kMinimapPositionKey = "minimap_position";
inline const char* const kMinimapSizeKey = "minimap_size";
inline const char* const kMinimapOrientationKey = "minimap_orientation";
inline const char* const kMinimapHighlightActiveKey = "minimap_highlight_active";

// Stable, non-localized strings written to the configuration file.
inline const char* MinimapPositionName(e_MinimapPosition position) {
  switch (position) {
    case e_MinimapPosition::Top: return "top";
    case e_MinimapPosition::Left: return "left";
    case e_MinimapPosition::Right: return "right";
    case e_MinimapPosition::Bottom:
    default: return "bottom";
  }
}

inline const char* MinimapOrientationName(e_MinimapOrientation orientation) {
  return orientation == e_MinimapOrientation::Vertical ? "vertical" : "horizontal";
}

// Missing, malformed or out-of-range stored values fall back to the historical
// default so existing users and corrupt configurations behave exactly as before.
inline e_MinimapPosition SanitizeMinimapPosition(const std::string& value) {
  if (value == "top") return e_MinimapPosition::Top;
  if (value == "left") return e_MinimapPosition::Left;
  if (value == "right") return e_MinimapPosition::Right;
  return e_MinimapPosition::Bottom;
}

inline e_MinimapOrientation SanitizeMinimapOrientation(const std::string& value) {
  if (value == "vertical") return e_MinimapOrientation::Vertical;
  return e_MinimapOrientation::Horizontal;
}

// Stable, non-localized strings for the highlight mode. "on" is the default and
// reproduces the historical behaviour, so existing users keep their highlights.
inline const char* MinimapHighlightModeName(e_MinimapHighlightMode mode) {
  switch (mode) {
    case e_MinimapHighlightMode::Off: return "off";
    case e_MinimapHighlightMode::OnExceptCpu: return "on_except_cpu";
    case e_MinimapHighlightMode::On:
    default: return "on";
  }
}

// Missing, malformed or out-of-range stored values fall back to On so existing
// users and corrupt configurations keep the historical highlighting.
inline e_MinimapHighlightMode SanitizeMinimapHighlightMode(const std::string& value) {
  if (value == "off") return e_MinimapHighlightMode::Off;
  if (value == "on_except_cpu") return e_MinimapHighlightMode::OnExceptCpu;
  return e_MinimapHighlightMode::On;
}

inline e_MinimapHighlightMode MinimapHighlightModeFromValue(int value) {
  if (value < 0 || value > 2) return e_Default_MinimapHighlightMode;
  return static_cast<e_MinimapHighlightMode>(value);
}

// The supported discrete sizes. 100% reproduces the original minimap.
inline const int* MinimapSizes() {
  static const int kSizes[4] = {100, 150, 200, 250};
  return kSizes;
}
inline const int kMinimapSizeCount = 4;

// Snaps a stored percentage to the nearest supported size, clamping to the
// supported range, so an arbitrary or out-of-range value stays usable.
inline int SanitizeMinimapSize(int percent) {
  int best = MinimapSizes()[0];
  int bestDistance = std::abs(percent - best);
  for (int i = 1; i < kMinimapSizeCount; i++) {
    const int distance = std::abs(percent - MinimapSizes()[i]);
    if (distance < bestDistance) {
      best = MinimapSizes()[i];
      bestDistance = distance;
    }
  }
  return best;
}

inline float MinimapScale(int percent) {
  return SanitizeMinimapSize(percent) / 100.0f;
}

inline e_MinimapPosition MinimapPositionFromValue(int value) {
  if (value < 0) return e_MinimapPosition::Bottom;
  if (value > 3) return e_MinimapPosition::Bottom;
  return static_cast<e_MinimapPosition>(value);
}

inline e_MinimapOrientation MinimapOrientationFromValue(int value) {
  return value == static_cast<int>(e_MinimapOrientation::Vertical)
             ? e_MinimapOrientation::Vertical
             : e_MinimapOrientation::Horizontal;
}

// --- pitch -> minimap coordinate mapping ------------------------------------

// World pitch coordinates are centred at the origin: x in [-55, 55] (the long
// axis, goals at the x ends) and y in [-36, 36] (the short axis). Both halves are
// passed in so this stays a pure function.
//
// The background texture's playable-pitch markings do NOT fill the whole image:
// measured against radar.png (1100x720) the goal lines sit at x=22.5/1077.5 and
// the touchlines at y=14.5/704.5, leaving a ~2% margin on every side (about 2.35 m
// behind each goal line and 1.54 m outside each touchline at the texture's scale).
// So the world pitch rectangle must map onto that central field region, NOT onto
// the full texture -- otherwise goalkeepers behind the goal line are drawn out in
// the margin and players outside the touchline are pulled inside it. Both the
// background and every marker use this same field geometry, so they stay aligned.
//
// Horizontal orientation: the long axis runs left-to-right, world +y (the far
// touchline) maps to the top, team 0 (side -1, world -x) sits at the left goal and
// team 1 at the right goal.
//
// Vertical orientation: the long axis runs bottom-to-top, matching the Vertical
// camera. That camera looks along +X from behind the -X goal, so the far goal
// (world +x) is at the top of the screen and the near goal (-x) at the bottom; the
// minimap reproduces that exactly. World +y maps to the left, matching the rotated
// background.
// Fraction of the background texture (and so of the minimap box) occupied by the
// playable-pitch markings, measured from radar.png: the markings span 1055 of 1100
// px horizontally and 690 of 720 px vertically, i.e. a 2% margin each side. The
// world pitch rectangle maps onto this central region, so the field lines land on
// the drawn markings and anything beyond them maps into the surrounding margin.
inline const float kMinimapFieldFraction = 0.96f;

inline void MinimapMapPitchToRadar(float worldX, float worldY, float pitchHalfLong,
                                     float pitchHalfShort, e_MinimapOrientation orientation,
                                     float& radarX, float& radarY) {
  // Where the world pitch sits inside the minimap box, as a 0..1 fraction (y down).
  // The pitch markings fill kMinimapFieldFraction of the background texture, centred,
  // so the field lines land on the drawn touchlines/goal lines and anything beyond
  // them (keepers, throw-ins) maps into the margin outside the markings.
  float nx, ny;
  if (orientation == e_MinimapOrientation::Vertical) {
    nx = 0.5f - worldY / (pitchHalfShort * 2.0f);  // world +y -> left
    ny = 0.5f - worldX / (pitchHalfLong * 2.0f);   // far goal (+x) at the top
  } else {
    nx = 0.5f + worldX / (pitchHalfLong * 2.0f);  // team 0's goal (-x) at the left
    ny = 0.5f - worldY / (pitchHalfShort * 2.0f); // world +y (far touchline) at the top
  }
  radarX = 0.5f + (nx - 0.5f) * kMinimapFieldFraction;
  radarY = 0.5f + (ny - 0.5f) * kMinimapFieldFraction;
}

// Rotation applied to the pitch-background texture for Vertical orientation, in
// degrees, using the SDL_gfx rotozoomSurface convention. Measured empirically: a
// POSITIVE angle rotates the image clockwise on screen (the source's left edge
// moves to the bottom), so a NEGATIVE angle rotates counter-clockwise. The source
// radar.png is landscape with its long axis (world x) running left-right and the
// near goal (world -x) on the left. A -90 (counter-clockwise) rotation moves the
// -x edge to the TOP and the +x edge to the BOTTOM, matching the Vertical camera
// (far goal +x at the top, near goal -x at the bottom) and MinimapMapPitchToRadar's
// vertical placement. Horizontal uses 0 (no rotation). The rotation is applied to
// the whole texture before it is scaled, so the rotated background keeps the
// texture's aspect ratio (width and height simply swap) and the markers use the
// same field geometry, keeping background and markers aligned.
inline const float kMinimapVerticalRotationDeg = -90.0f;

// --- layout geometry --------------------------------------------------------

// Everything the radar needs to place its background and markers, computed in
// screen percentages so it stays a pure function (testable without a window
// manager). width/height are the radar view's size; bgWidth/bgHeight the pitch
// background's size inside it; bgX/bgY the background's offset within the view.
struct MinimapLayout {
  float width = 0;
  float height = 0;
  float bgWidth = 0;
  float bgHeight = 0;
  float bgX = 0;
  float bgY = 0;
};

// Screen-edge padding and the reserved top/bottom HUD bands, in screen percent.
// kRadarEdgePadding matches the bottom HUD player-indicator panels' ~1.5% inset.
// kRadarTopReserved sits below the top-centre scoreboard (y 2..6%) and the stats
// overlay that follows it, so the Top position never covers the clock/score.
// kRadarBottomReserved is the bottom margin; 4% reproduces the original radar,
// whose background bottom edge sat at y=96.
inline const float kRadarEdgePadding = 1.5f;
inline const float kRadarTopReserved = 10.0f;
inline const float kRadarBottomReserved = 4.0f;

// The pitch background's texture is 1100x720; the long axis is the touchline
// (world x). 100% reproduces the original radar, whose view was 24x18 percent
// with a 27.5x18 background centred inside it.
inline const float kRadarBaseHeightPercent = 18.0f;
inline const float kRadarBaseWidthPercent = 27.5f;
inline const float kRadarHorizontalAspect = 550.0f / 360.0f;
inline const float kRadarVerticalAspect = 360.0f / 550.0f;

// Computes the radar geometry for a given edge, size and orientation. The radar
// is anchored to the selected edge (so a large minimap grows inward from that
// edge rather than drifting), then clamped so it stays fully on screen.
//
// The two overloads differ only in how width maps to pixels. The GUI's percent
// space is NOT isotropic: GetCoordinates scales width by the canvas width and
// height by the canvas height, so an on-screen pixel aspect equals the
// percent-space width/height ratio times the window's aspectRatio. The
// aspect-aware overload below divides widths by that aspectRatio (the same
// correction Gui2WindowManager::GetWidthPercentForHeight applies), so the
// rendered background keeps the texture's true proportions instead of being
// stretched wide on a 16:9 screen. The default overload keeps the historic
// isotropic (square percent-space) behaviour for callers without a window.
inline MinimapLayout ComputeMinimapLayout(float windowWidthPercent, float windowHeightPercent,
                                          e_MinimapPosition position,
                                          e_MinimapOrientation orientation, int sizePercent,
                                          float aspectRatio) {
  MinimapLayout layout;
  // Guard against a degenerate window aspect; fall back to isotropic percent space.
  const float aspect = (aspectRatio > 0.0f) ? aspectRatio : 1.0f;
  const float scale = MinimapScale(sizePercent);
  const float availableWidth =
      windowWidthPercent - kRadarEdgePadding * 2.0f;
  const float availableHeight = windowHeightPercent - kRadarTopReserved - kRadarBottomReserved;
  if (availableWidth <= 0.0f || availableHeight <= 0.0f)
    return layout;

  float bgWidth, bgHeight;
  if (orientation == e_MinimapOrientation::Vertical) {
    // The pitch's long axis is drawn vertically, so the background is a tall box
    // that preserves the texture's 360x550 proportions. Divide the width by the
    // window aspect so the ON-SCREEN pixel ratio is 360/550 (portrait), not
    // (360/550)*aspectRatio (which renders landscape-wide).
    bgHeight = kRadarBaseHeightPercent * scale;
    bgWidth = bgHeight * kRadarVerticalAspect / aspect;
  } else {
    // Horizontal keeps the texture's 550/360 proportions; the same aspect
    // division restores the original radar's on-screen width.
    bgHeight = kRadarBaseHeightPercent * scale;
    bgWidth = bgHeight * kRadarHorizontalAspect / aspect;
  }
  // Keep the (already proportional) background inside the available area.
  const float fitScale = std::min(1.0f, std::min(availableWidth / bgWidth, availableHeight / bgHeight));
  bgWidth *= fitScale;
  bgHeight *= fitScale;

  // The radar view tightly wraps the background.
  layout.bgWidth = bgWidth;
  layout.bgHeight = bgHeight;
  layout.width = bgWidth;
  layout.height = bgHeight;
  layout.bgX = 0.0f;
  layout.bgY = 0.0f;

  float x, y;
  switch (position) {
    case e_MinimapPosition::Top:
      x = (windowWidthPercent - bgWidth) * 0.5f;
      y = kRadarTopReserved;
      break;
    case e_MinimapPosition::Left:
      x = kRadarEdgePadding;
      y = kRadarTopReserved + (availableHeight - bgHeight) * 0.5f;
      break;
    case e_MinimapPosition::Right:
      x = windowWidthPercent - kRadarEdgePadding - bgWidth;
      y = kRadarTopReserved + (availableHeight - bgHeight) * 0.5f;
      break;
    case e_MinimapPosition::Bottom:
    default:
      x = (windowWidthPercent - bgWidth) * 0.5f;
      y = windowHeightPercent - kRadarBottomReserved - bgHeight;
      break;
  }

  // Clamp so the minimap is always fully inside the visible screen.
  const float maxX = windowWidthPercent - bgWidth;
  const float maxY = windowHeightPercent - bgHeight;
  layout.bgX = std::clamp(x, 0.0f, maxX);
  layout.bgY = std::clamp(y, 0.0f, maxY);
  return layout;
}

// Isotropic (square percent-space) convenience overload for callers without a
// window aspect; equivalent to passing aspectRatio = 1.0.
inline MinimapLayout ComputeMinimapLayout(float windowWidthPercent, float windowHeightPercent,
                                          e_MinimapPosition position,
                                          e_MinimapOrientation orientation, int sizePercent) {
  return ComputeMinimapLayout(windowWidthPercent, windowHeightPercent, position, orientation,
                              sizePercent, 1.0f);
}

// --- shared on-screen geometry model ----------------------------------------

// Base length of the minimap's SHORT axis as a percent of window HEIGHT, before
// the size multiplier. 18% reproduces the original radar, whose background was
// 297x194 px on a 1920x1080 screen (short axis = height = 18% of 1080). The long
// axis follows from the texture's aspect ratio, so:
//   Horizontal 100% -> 297x194 px (long axis = width)
//   Vertical   100% -> 194x297 px (long axis = height)
// i.e. Vertical is exactly the rotated twin of Horizontal, with the same
// footprint and the texture's true proportions at every size.
inline const float kRadarBaseShortAxisPercent = 18.0f;

// The background texture's long-axis / short-axis pixel ratio (1100x720). This is
// the same for both orientations -- only which screen axis is "long" swaps.
inline const float kRadarLongShortAspect = 1100.0f / 720.0f;

// Base marker diameters as a fraction of the SHORT axis, chosen so that at 100%
// they match the original radar exactly (avatar 1.6%/18% and ball 1.2%/18% of the
// short axis). Anchoring them to the minimap's short axis (rather than the screen)
// makes them scale with the minimap and keep their proportion to the pitch.
inline const float kMarkerAvatarShortFraction = 1.6f / 18.0f;
inline const float kMarkerBallShortFraction = 1.2f / 18.0f;

// The complete minimap geometry computed in SCREEN PIXELS. This is the single
// source of truth consumed by BOTH the background and the markers, so they can
// never diverge: the background fills BackgroundW x BackgroundH at
// (BackgroundX, BackgroundY), and every marker maps world coordinates through
// WorldToScreenPixels using the Field* bounds derived from that same rectangle.
//
// Percent-space is only used at the GUI boundary (SetPosition/SetSize), where it
// is recovered from these pixels via the window manager's anisotropic converters.
struct MinimapScreenGeometry {
  // Background (pitch texture) rectangle on screen, in pixels.
  float BackgroundX = 0;
  float BackgroundY = 0;
  float BackgroundW = 0;
  float BackgroundH = 0;

  // The playable-pitch markings inside the background rectangle, in pixels. The
  // texture's markings fill kMinimapFieldFraction of the image, centred, so the
  // world pitch maps onto this sub-rectangle and anything beyond it (keepers,
  // throw-ins) falls into the surrounding margin -- never inside the lines.
  float FieldX = 0;
  float FieldY = 0;
  float FieldW = 0;
  float FieldH = 0;

  // Marker diameters in screen pixels (square: width == height).
  float AvatarSizePx = 0;
  float BallSizePx = 0;

  float Scale = 1.0f;

  // Maps a world pitch position (x long axis, y short axis) to a screen-pixel
  // centre for its marker, using the same field rectangle the background draws.
  // Vertical: long axis bottom-to-top (far goal +x at the top), world +y right.
  // Horizontal: long axis left-to-right (team 0's -x goal at the left),
  // world +y (far touchline) at the top.
  void WorldToScreenPixels(float worldX, float worldY, e_MinimapOrientation orientation,
                           float& screenX, float& screenY) const {
    float nx, ny;  // 0..1 across the whole background box, y down
    if (orientation == e_MinimapOrientation::Vertical) {
      nx = 0.5f - worldY / (pitchHalfH * 2.0f);  // world +y (far touchline) -> left
      ny = 0.5f - worldX / (pitchHalfW * 2.0f);  // far goal (+x) at the top
    } else {
      nx = 0.5f + worldX / (pitchHalfW * 2.0f);  // team 0's goal (-x) at the left
      ny = 0.5f - worldY / (pitchHalfH * 2.0f);  // world +y (far touchline) at the top
    }
    // The world pitch occupies the central kMinimapFieldFraction of the box;
    // compress around the centre so the field lines land on the drawn markings.
    nx = 0.5f + (nx - 0.5f) * kMinimapFieldFraction;
    ny = 0.5f + (ny - 0.5f) * kMinimapFieldFraction;
    screenX = BackgroundX + nx * BackgroundW;
    screenY = BackgroundY + ny * BackgroundH;
  }
};

// Computes the full on-screen geometry for an edge, size and orientation, given
// the real window size in pixels. The SHORT axis is sized first
// (kRadarBaseShortAxisPercent of window height times the size multiplier), the
// long axis follows from the texture's aspect ratio, then the whole box is fit
// inside the usable area and anchored to the selected edge. Because the box
// always keeps the texture's proportions and both orientations share one footprint,
// the size setting scales the whole minimap coherently.
inline MinimapScreenGeometry ComputeMinimapScreenGeometry(int windowWidthPx, int windowHeightPx,
                                                          e_MinimapPosition position,
                                                          e_MinimapOrientation orientation,
                                                          int sizePercent) {
  MinimapScreenGeometry g;
  if (windowWidthPx <= 0 || windowHeightPx <= 0)
    return g;

  const float scale = MinimapScale(sizePercent);
  g.Scale = scale;

  // Short axis from window height; long axis from the texture's aspect ratio.
  const float shortPx = kRadarBaseShortAxisPercent * 0.01f * windowHeightPx * scale;
  const float longPx = shortPx * kRadarLongShortAspect;
  const bool vertical = (orientation == e_MinimapOrientation::Vertical);
  float bgW = vertical ? shortPx : longPx;
  float bgH = vertical ? longPx : shortPx;

  // Fit the (already proportional) box inside the usable area, preserving ratio.
  const float usableW = windowWidthPx * 0.01f * (100.0f - kRadarEdgePadding * 2.0f);
  const float usableH =
      windowHeightPx * 0.01f * (100.0f - kRadarTopReserved - kRadarBottomReserved);
  const float fit = std::min(1.0f, std::min(usableW / bgW, usableH / bgH));
  bgW *= fit;
  bgH *= fit;

  // Anchor to the selected edge, then clamp fully on screen.
  const float padPx = windowWidthPx * 0.01f * kRadarEdgePadding;
  const float topPx = windowHeightPx * 0.01f * kRadarTopReserved;
  const float bottomPx = windowHeightPx * 0.01f * kRadarBottomReserved;
  float x;
  float y;
  switch (position) {
    case e_MinimapPosition::Top:
      x = (windowWidthPx - bgW) * 0.5f;
      y = topPx;
      break;
    case e_MinimapPosition::Left:
      x = padPx;
      y = topPx + (windowHeightPx - topPx - bottomPx - bgH) * 0.5f;
      break;
    case e_MinimapPosition::Right:
      x = windowWidthPx - padPx - bgW;
      y = topPx + (windowHeightPx - topPx - bottomPx - bgH) * 0.5f;
      break;
    case e_MinimapPosition::Bottom:
    default:
      x = (windowWidthPx - bgW) * 0.5f;
      y = windowHeightPx - bottomPx - bgH;
      break;
  }
  x = std::clamp(x, 0.0f, windowWidthPx - bgW);
  y = std::clamp(y, 0.0f, windowHeightPx - bgH);

  g.BackgroundX = x;
  g.BackgroundY = y;
  g.BackgroundW = bgW;
  g.BackgroundH = bgH;

  // The playable markings are the central kMinimapFieldFraction of the box.
  const float marginX = bgW * (1.0f - kMinimapFieldFraction) * 0.5f;
  const float marginY = bgH * (1.0f - kMinimapFieldFraction) * 0.5f;
  g.FieldX = x + marginX;
  g.FieldY = y + marginY;
  g.FieldW = bgW - marginX * 2.0f;
  g.FieldH = bgH - marginY * 2.0f;

  // Markers scale with the minimap's short axis so they stay proportionate to the
  // pitch at every size (and match the original radar at 100%).
  g.AvatarSizePx = shortPx * kMarkerAvatarShortFraction;
  g.BallSizePx = shortPx * kMarkerBallShortFraction;
  return g;
}

// --- player-dot sprite selection --------------------------------------------

// Ordinary player dots are the team-coloured sprite: a red (team 1) or blue
// (team 0) centre with a thin white outer ring. A player whose above-player name
// indicator is currently active is drawn with the highlighted variant instead,
// which keeps the same red/blue centre and the same outer silhouette but replaces
// the thin white ring with a much thicker yellow one (>= 3x the white ring), so
// controlled / selected players are immediately identifiable on the minimap. Both
// variants are 64x64 with identical alpha, so swapping between them for a given
// dot never changes that dot's on-screen size or position.
inline const char* const kMinimapAvatarSpriteTeam0 = "media/menu/radar/p1.png";
inline const char* const kMinimapAvatarSpriteTeam1 = "media/menu/radar/p2.png";
inline const char* const kMinimapAvatarSpriteTeam0Highlight =
    "media/menu/radar/p1_highlight.png";
inline const char* const kMinimapAvatarSpriteTeam1Highlight =
    "media/menu/radar/p2_highlight.png";

// Resolves the player-dot sprite for a team (0 or 1) and the player's above-player
// name-indicator state. Pure so the selection is testable without a window manager
// or a live match. The highlight flag comes from Player::IsNameIndicatorActive()
// (the same condition that drives the on-pitch caption), never from the
// bottom-corner HUD indicators or from human ownership alone.
inline const char* MinimapAvatarSprite(int teamID, bool nameIndicatorActive) {
  if (teamID == 0)
    return nameIndicatorActive ? kMinimapAvatarSpriteTeam0Highlight
                               : kMinimapAvatarSpriteTeam0;
  return nameIndicatorActive ? kMinimapAvatarSpriteTeam1Highlight
                             : kMinimapAvatarSpriteTeam1;
}

// Resolves whether a given player dot is highlighted, combining the persisted
// highlight mode with the two per-player graphics-thread-safe snapshots the radar
// already has: whether the above-player name indicator is rendered, and whether
// the player is a CPU-controlled active player (a CPU side's designated possession
// player, which OnExceptCpu suppresses). Pure so the selection is testable without
// a window manager or a live match.
//
//   Off          -> never highlighted
//   On           -> highlighted whenever the name indicator is shown (historical)
//   OnExceptCpu  -> highlighted unless it is the CPU-controlled active player
//
inline bool MinimapHighlightActive(e_MinimapHighlightMode mode, bool nameIndicatorShown,
                                   bool cpuControlledActive) {
  switch (mode) {
    case e_MinimapHighlightMode::Off:
      return false;
    case e_MinimapHighlightMode::OnExceptCpu:
      return nameIndicatorShown && !cpuControlledActive;
    case e_MinimapHighlightMode::On:
    default:
      return nameIndicatorShown;
  }
}

}  // namespace blunted

#endif
