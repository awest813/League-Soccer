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
  Gui2Radar(Gui2WindowManager* windowManager, const std::string& name, float x_percent,
            float y_percent, float width_percent, float height_percent, Match* match,
            const Vector3& color1_1, const Vector3& color1_2, const Vector3& color2_1,
            const Vector3& color2_2);
  virtual ~Gui2Radar();

  void ReloadAvatars(int teamID, unsigned int playerCount);

  // Applies new position/size/orientation settings, re-laying out the pitch
  // background and marker sizes to match. Safe to call mid-match.
  void ApplySettings(e_MinimapPosition position, int sizePercent,
                     e_MinimapOrientation orientation);
  e_MinimapPosition GetMinimapPosition() const { return position; }
  int GetSizePercent() const { return sizePercent; }
  e_MinimapOrientation GetOrientation() const { return orientation; }

  virtual void Process();
  virtual void Put();

protected:
  void ApplyLayout();

  // Converts a screen-pixel length to window-relative percent. Width and height use
  // different divisors because the GUI scales them anisotropically; feeding a square
  // pixel size through both keeps markers square on screen.
  float PercentWidth(float pixels) const;
  float PercentHeight(float pixels) const;

  Gui2RadarBackground* bg;
  std::vector<Gui2Image*> team1avatars;
  std::vector<Gui2Image*> team2avatars;
  Gui2Image* ball;

  Match* match;

  e_MinimapPosition position;
  int sizePercent;
  e_MinimapOrientation orientation;

  // The single source of truth for background AND marker placement, computed in
  // screen pixels by ApplyLayout. Put() maps world coordinates through this same
  // geometry, so markers can never drift from the pitch background.
  MinimapScreenGeometry screenGeom;
  int screenWidthPx = 0;
  int screenHeightPx = 0;

  // Marker diameters in screen pixels (square). Converted to percent only at the
  // Gui2Image boundary so the sprites keep their shape at any window size.
  float ballSizePx = 0.0f;
  float avatarSizePx = 0.0f;

  Vector3 color1_1, color1_2, color2_1, color2_2;
};

}  // namespace blunted

#endif
