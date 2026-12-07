#ifndef _HPP_GUI2_VIEW_RADAR
#define _HPP_GUI2_VIEW_RADAR

#include "menu/ingame/minimapsettings.hpp"
#include "scene/objects/image2d.hpp"
#include "utils/gui2/view.hpp"
#include "utils/gui2/widgets/image.hpp"

#include <SDL2/SDL.h>
#include <SDL2/SDL2_rotozoom.h>

class Match;

namespace blunted {

// The pitch-background image. Identical to Gui2Image except that it can rotate
// the source texture (used for Vertical orientation) before scaling it into the
// widget box. Keeping the rotation here means the background and the markers are
// driven by the same orientation setting and stay aligned.
class Gui2RadarBackground : public Gui2Image {
public:
  Gui2RadarBackground(Gui2WindowManager* windowManager, const std::string& name,
                      float x_percent, float y_percent, float width_percent,
                      float height_percent)
      : Gui2Image(windowManager, name, x_percent, y_percent, width_percent, height_percent),
        rotationDeg(0.0f) {}

  // Sets the counter-clockwise rotation (degrees) applied to the source texture
  // before it is scaled into the widget box. 0 reproduces the unrotated image.
  void SetRotationDeg(float deg) {
    if (deg == rotationDeg)
      return;
    rotationDeg = deg;
    Redraw();
  }

  virtual void Redraw();

protected:
  float rotationDeg;
};

class Gui2Radar : public Gui2View {
public:
  // How the radar's on-screen rectangle is derived. Edge mode anchors it to a
  // screen edge (the HUD minimap); Rect mode fills an explicit pixel rectangle
  // handed in by the owning container (the pause-menu minimap).
  enum class LayoutMode {
    Edge = 0,
    Rect
  };

  Gui2Radar(Gui2WindowManager* windowManager, const std::string& name, float x_percent,
            float y_percent, float width_percent, float height_percent, Match* match,
            const Vector3& color1_1, const Vector3& color1_2, const Vector3& color2_1,
            const Vector3& color2_2);
  virtual ~Gui2Radar();

  void ReloadAvatars(int teamID, unsigned int playerCount);

  // Applies new position/size/orientation/highlight settings, re-laying out the
  // pitch background and marker sizes to match. Safe to call mid-match. Changing
  // the highlight mode drops the cached highlight state so Put() re-resolves every
  // avatar's sprite against the new mode on its next pass.
  void ApplySettings(e_MinimapPosition position, int sizePercent,
                     e_MinimapOrientation orientation,
                     e_MinimapHighlightMode highlightMode);
  e_MinimapPosition GetMinimapPosition() const { return position; }
  int GetSizePercent() const { return sizePercent; }
  e_MinimapOrientation GetOrientation() const { return orientation; }
  e_MinimapHighlightMode GetHighlightMode() const { return highlightMode; }

  // Embeds the radar in a fixed pixel rectangle (in canvas coordinates) owned by
  // the parent container instead of anchoring it to a screen edge. The pitch
  // background is fitted inside the rectangle and every marker is placed relative
  // to it, so the minimap never leaves its allocated area. Rectangles are in the
  // same canvas pixel space GetCoordinates hands to the images, so the owner can
  // resolve its own area with GetViewRect.
  void EmbedInRect(int rectX, int rectY, int rectW, int rectH);
  LayoutMode GetLayoutMode() const { return layoutMode; }

  virtual void Process();
  virtual void Put();

protected:
  void ApplyLayout();

  // Converts a screen-pixel length to the percent this view's coordinates use.
  // In edge mode that is window-relative percent; in rect mode it is relative to
  // the embedded rectangle, which is what the radar view's own coordinates are
  // expressed in once it fills its container. Width and height use different
  // divisors because the GUI scales them anisotropically; feeding a square pixel
  // size through both keeps markers square on screen.
  float PercentWidth(float pixels) const;
  float PercentHeight(float pixels) const;

  Gui2RadarBackground* bg;
  std::vector<Gui2Image*> team1avatars;
  std::vector<Gui2Image*> team2avatars;
  // Per-avatar record of the above-player name-indicator state the avatar's sprite
  // was last loaded for (parallel to team1avatars / team2avatars). The minimap
  // draws on the graphics thread and a Gui2Image reloads its texture on LoadImage,
  // so each avatar's sprite is swapped only when its player's indicator state
  // actually flips -- never every frame.
  std::vector<bool> team1highlighted;
  std::vector<bool> team2highlighted;
  Gui2Image* ball;

  Match* match;

  e_MinimapPosition position;
  int sizePercent;
  e_MinimapOrientation orientation;
  e_MinimapHighlightMode highlightMode;

  // The single source of truth for background AND marker placement, computed in
  // screen pixels by ApplyLayout. Put() maps world coordinates through this same
  // geometry, so markers can never drift from the pitch background.
  MinimapScreenGeometry screenGeom;
  int screenWidthPx = 0;
  int screenHeightPx = 0;

  // Layout mode and, in rect mode, the embedded rectangle in canvas pixels. The
  // radar view fills this rectangle and every coordinate (background position,
  // marker positions and sizes) is expressed relative to it.
  LayoutMode layoutMode = LayoutMode::Edge;
  int rectX = 0;
  int rectY = 0;
  int rectW = 0;
  int rectH = 0;

  // Marker diameters in screen pixels (square). Converted to percent only at the
  // Gui2Image boundary so the sprites keep their shape at any window size.
  float ballSizePx = 0.0f;
  float avatarSizePx = 0.0f;

  Vector3 color1_1, color1_2, color2_1, color2_2;
};

}  // namespace blunted

#endif
