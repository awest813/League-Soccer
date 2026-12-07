

#include "radar.hpp"

#include <algorithm>
#include <cmath>

#include <SDL2/SDL.h>
#include <SDL2/SDL2_rotozoom.h>

#include "../../gamedefines.hpp"
#include "../../onthepitch/match.hpp"
#include "utils/gui2/windowmanager.hpp"

namespace blunted {

// Draws the pitch background, rotating the source texture (Vertical orientation)
// before scaling it into the widget box. Everything else matches Gui2Image::Redraw,
// including the alpha-preserving blit and the surface-ownership handoff to the
// target Image2D (SetData frees the previous surface).
void Gui2RadarBackground::Redraw() {
  if (!imageSource) {
    return;
  }

  boost::intrusive_ptr<Resource<Surface>> sourceSurfaceRes = imageSource->GetImage();
  if (!sourceSurfaceRes) {
    return;
  }
  sourceSurfaceRes->resourceMutex.lock();

  SDL_Surface* imageSurfTmp = sourceSurfaceRes->GetResource()->GetData();
  const bool hasRenderableSurface =
      imageSurfTmp != nullptr && imageSurfTmp->w > 0 && imageSurfTmp->h > 0;

  int x, y, w, h;
  windowManager->GetCoordinates(x_percent, y_percent, width_percent, height_percent, x, y, w, h);

  if (!hasRenderableSurface || w <= 0 || h <= 0) {
    sourceSurfaceRes->resourceMutex.unlock();
    return;
  }

  // Rotate first (no-op at 0 degrees for Horizontal), then scale the rotated
  // result to exactly fill the widget box so the pitch keeps filling the view.
  SDL_Surface* rotatedSurf = rotationDeg != 0.0f
                                 ? rotozoomSurface(imageSurfTmp, rotationDeg, 1.0, SMOOTHING_ON)
                                 : imageSurfTmp;
  if (rotationDeg != 0.0f && !rotatedSurf) {
    sourceSurfaceRes->resourceMutex.unlock();
    Log(e_Warning, "Gui2RadarBackground", "Redraw", "Failed to rotate source image");
    return;
  }

  const double zoomx = static_cast<double>(w) / rotatedSurf->w;
  const double zoomy = static_cast<double>(h) / rotatedSurf->h;
  SDL_Surface* imageSurf = zoomSurface(rotatedSurf, zoomx, zoomy, SMOOTHING_ON);
  if (rotatedSurf != imageSurfTmp) {
    SDL_FreeSurface(rotatedSurf);
  }
  sourceSurfaceRes->resourceMutex.unlock();

  if (!imageSurf) {
    Log(e_Warning, "Gui2RadarBackground", "Redraw", "Failed to scale source image");
    return;
  }

  boost::intrusive_ptr<Resource<Surface>> targetSurfaceRes = image->GetImage();
  targetSurfaceRes->resourceMutex.lock();
  targetSurfaceRes->GetResource()->SetData(imageSurf);
  targetSurfaceRes->resourceMutex.unlock();

  image->OnChange();
}

Gui2Radar::Gui2Radar(Gui2WindowManager* windowManager, const std::string& name, float x_percent,
                     float y_percent, float width_percent, float height_percent, Match* match,
                     const Vector3& color1_1, const Vector3& color1_2, const Vector3& color2_1,
                     const Vector3& color2_2)
    : Gui2View(windowManager, name, x_percent, y_percent, width_percent, height_percent),
      match(match),
      position(e_Default_MinimapPosition),
      sizePercent(_default_MinimapSize),
      orientation(e_Default_MinimapOrientation),
      highlightMode(e_Default_MinimapHighlightMode),
      color1_1(color1_1),
      color1_2(color1_2),
      color2_1(color2_1),
      color2_2(color2_2) {
  // todo: use colors!

  // The pitch background fills the radar container; its screen position comes from
  // the container itself (set in ApplyLayout), so it is placed at (0,0) here.
  bg = new Gui2RadarBackground(windowManager, "bg_radar", 0, 0, width_percent, height_percent);
  this->AddView(bg);
  bg->LoadImage("media/menu/radar/radar.png");
  bg->Show();

  ball = new Gui2Image(windowManager, "radar_ball", 0, 0, 1, 1);
  this->AddView(ball);
  ball->LoadImage("media/menu/radar/ball.png");
  ball->Show();

  ApplySettings(position, sizePercent, orientation, highlightMode);

  this->Show();
}

Gui2Radar::~Gui2Radar() {}

void Gui2Radar::ApplySettings(e_MinimapPosition newPosition, int newSizePercent,
                              e_MinimapOrientation newOrientation,
                              e_MinimapHighlightMode newHighlightMode) {
  position = newPosition;
  sizePercent = SanitizeMinimapSize(newSizePercent);
  orientation = newOrientation;
  highlightMode = newHighlightMode;

  ApplyLayout();

  // Marker sizes come straight from the shared pixel geometry, so they scale with
  // the minimap and keep a square on-screen shape (width == height in pixels).
  ballSizePx = screenGeom.BallSizePx;
  avatarSizePx = screenGeom.AvatarSizePx;
  ball->SetSize(PercentWidth(ballSizePx), PercentHeight(ballSizePx));

  // Existing avatars were sized for the previous scale; drop them so Put()
  // recreates them at the new size. Clearing the highlight bookkeeping too means
  // Put() re-resolves every avatar's sprite under the new highlight mode.
  for (auto* avatar : team1avatars) {
    avatar->Exit();
    delete avatar;
  }
  team1avatars.clear();
  team1highlighted.clear();
  for (auto* avatar : team2avatars) {
    avatar->Exit();
    delete avatar;
  }
  team2avatars.clear();
  team2highlighted.clear();
}

// Converts a screen-pixel length to the percent this view's coordinates use.
// The GUI's percent space is parent-summed and scaled against the FULL canvas by
// GetCoordinates, never against the parent box, so the divisor is always the
// canvas dimension in both layout modes. It is anisotropic (width scales by the
// canvas width, height by the canvas height), so feeding a square pixel size
// through both keeps markers square on screen. Container offsets are handled by
// the radar's own position (see ApplyLayout), not by changing these divisors.
float Gui2Radar::PercentWidth(float pixels) const {
  return (screenWidthPx > 0) ? pixels * 100.0f / float(screenWidthPx) : 0.0f;
}
float Gui2Radar::PercentHeight(float pixels) const {
  return (screenHeightPx > 0) ? pixels * 100.0f / float(screenHeightPx) : 0.0f;
}

// Resolves the radar's own position and size, plus its background child's, from
// the shared screen-pixel geometry. Edge mode places the view at the background's
// window-percent position; rect mode makes the view fill its embedded rectangle.
// Percent coordinates are expressed in whatever container the radar view lives in
// (the window root in edge mode, the pause-menu frame in rect mode), so the pixel
// geometry is converted through the matching container dimensions.
void Gui2Radar::ApplyLayout() {
  screenWidthPx = windowManager->GetWindowWidthPixels();
  screenHeightPx = windowManager->GetWindowHeightPixels();

  // Each mode recomputes the shared geometry from the CURRENT settings, so a
  // later ApplySettings (e.g. the pause menu overriding the size) re-lays out.
  if (layoutMode == LayoutMode::Rect) {
    screenGeom = ComputeMinimapRectGeometry(rectW, rectH, screenHeightPx, orientation,
                                            sizePercent);
  } else {
    screenGeom = ComputeMinimapScreenGeometry(screenWidthPx, screenHeightPx, position,
                                              orientation, sizePercent);
  }

  const float bgWPercent = PercentWidth(screenGeom.BackgroundW);
  const float bgHPercent = PercentHeight(screenGeom.BackgroundH);

  if (layoutMode == LayoutMode::Rect) {
    // The radar view is a child of the embedding container, and the GUI resolves a
    // view's on-screen position by SUMMING its parent chain's percent and scaling
    // the total by the full canvas (GetDerivedPosition + GetCoordinates). So the
    // radar's own percent must be the background's absolute canvas position minus
    // whatever the parent chain already contributes, otherwise the container offset
    // is double-counted and every child (background and markers alike) drifts off
    // the embedded rectangle. Placing the radar at the background's origin (not the
    // rectangle's) keeps it identical to edge mode: children are then positioned
    // relative to the background, which is exactly what Put()'s place() assumes.
    float parentXPercent = 0.0f, parentYPercent = 0.0f;
    if (const Gui2View* parent = GetParent())
      parent->GetDerivedPosition(parentXPercent, parentYPercent);

    const float radarAbsX = float(rectX) + screenGeom.BackgroundX;
    const float radarAbsY = float(rectY) + screenGeom.BackgroundY;
    this->SetPosition(PercentWidth(radarAbsX) - parentXPercent,
                      PercentHeight(radarAbsY) - parentYPercent);
    this->SetSize(bgWPercent, bgHPercent);
    bg->SetPosition(0.0f, 0.0f);
    bg->SetSize(bgWPercent, bgHPercent);
  } else {
    this->SetPosition(PercentWidth(screenGeom.BackgroundX), PercentHeight(screenGeom.BackgroundY));
    this->SetSize(bgWPercent, bgHPercent);
    bg->SetPosition(0.0f, 0.0f);
    bg->SetSize(bgWPercent, bgHPercent);
  }
  bg->SetRotationDeg(orientation == e_MinimapOrientation::Vertical
                          ? kMinimapVerticalRotationDeg
                          : 0.0f);
}

// Switches the radar to fill an explicit canvas-pixel rectangle owned by the
// parent container. Re-lays out the background inside that rectangle and drops
// cached avatars so Put() recreates them at the embedded marker sizes.
void Gui2Radar::EmbedInRect(int rectX, int rectY, int rectW, int rectH) {
  layoutMode = LayoutMode::Rect;
  this->rectX = rectX;
  this->rectY = rectY;
  this->rectW = rectW;
  this->rectH = rectH;

  // ApplyLayout recomputes the shared geometry for rect mode from the current
  // settings, so the embedded radar always matches its container and settings.
  ApplyLayout();

  ballSizePx = screenGeom.BallSizePx;
  avatarSizePx = screenGeom.AvatarSizePx;
  ball->SetSize(PercentWidth(ballSizePx), PercentHeight(ballSizePx));

  for (auto* avatar : team1avatars) {
    avatar->Exit();
    delete avatar;
  }
  team1avatars.clear();
  team1highlighted.clear();
  for (auto* avatar : team2avatars) {
    avatar->Exit();
    delete avatar;
  }
  team2avatars.clear();
  team2highlighted.clear();
}

void Gui2Radar::ReloadAvatars(int teamID, unsigned int playerCount) {
  auto& avatars = (teamID == 0) ? team1avatars : team2avatars;
  auto& highlighted = (teamID == 0) ? team1highlighted : team2highlighted;
  // Avatars are created on the ordinary (non-highlighted) team sprite; Put() swaps
  // individual dots to the highlighted sprite when their player's above-player name
  // indicator is active, and tracks that state in `highlighted`.
  const std::string imgPath = MinimapAvatarSprite(teamID, false);

  for (auto* avatar : avatars) {
    avatar->Exit();
    delete avatar;
  }
  avatars.clear();
  highlighted.clear();

  for (unsigned int i = 0; i < playerCount; i++) {
    Gui2Image* avatar =
        new Gui2Image(windowManager, "radar_avatar_" + int_to_str(teamID) + "_" + int_to_str(i), 0,
                      0, PercentWidth(avatarSizePx), PercentHeight(avatarSizePx));
    avatar->SetZPriority(0);
    this->AddView(avatar);
    avatar->LoadImage(imgPath);
    avatar->Show();
    avatars.push_back(avatar);
    highlighted.push_back(false);
  }
}

void Gui2Radar::Process() {}

void Gui2Radar::Put() {
  // Map a world pitch position to a container-relative percent position for a
  // marker of the given pixel size. WorldToScreenPixels yields the marker's on-
  // screen centre using the SAME field rectangle the background is drawn with, so
  // goal lines / touchlines land exactly on the background's markings and anything
  // outside the pitch falls into the surrounding margin. The screen pixel centre is
  // then converted to container-relative percent and shifted by half the marker's
  // pixel size so the sprite is centred on the point.
  auto place = [this](const Vector3& worldPos, float sizePx) -> Vector3 {
    float screenX = 0.0f, screenY = 0.0f;
    screenGeom.WorldToScreenPixels(worldPos.coords[0], worldPos.coords[1], orientation, screenX,
                                   screenY);
    const float x = (screenX - screenGeom.BackgroundX) - sizePx * 0.5f;
    const float y = (screenY - screenGeom.BackgroundY) - sizePx * 0.5f;
    return Vector3(PercentWidth(x), PercentHeight(y), 0);
  };

  Vector3 ballPos = place(match->GetBall()->Predict(0).Get2D(), ballSizePx);
  ball->SetPosition(ballPos.coords[0], ballPos.coords[1]);
  ball->SetZPriority(1);  // ball on top

  // get player positions
  for (int t = 0; t < 2; t++) {
    std::vector<Player*> teamPlayers;
    match->GetActiveTeamPlayers(t, teamPlayers);
    auto& avatars = (t == 0) ? team1avatars : team2avatars;
    auto& highlighted = (t == 0) ? team1highlighted : team2highlighted;

    if (teamPlayers.size() != avatars.size()) {
      ReloadAvatars(t, teamPlayers.size());
    }

    for (unsigned int i = 0; i < teamPlayers.size(); i++) {
      Vector3 pos = place(teamPlayers.at(i)->GetPosition(), avatarSizePx);
      avatars.at(i)->SetPosition(pos.coords[0], pos.coords[1]);

      // Highlight the dots whose above-player name indicator is currently rendered
      // on the pitch, filtered by the configured highlight mode. Both inputs are
      // graphics-thread-safe double-buffered snapshots the caption itself draws
      // from -- not live selection state, not the bottom-corner HUD -- so the
      // minimap highlights exactly the players with a visible name (minus the
      // CPU-controlled active player in "On, except CPU" mode) without a data
      // race. Team 0's dots are blue-centred, team 1's red-centred; only the outer
      // ring changes.
      const Player* player = teamPlayers.at(i);
      const bool indicatorActive = player->IsNameIndicatorShown();
      const bool cpuActive = player->IsHumanControlledActiveShown();
      const bool shouldHighlight =
          MinimapHighlightActive(highlightMode, indicatorActive, cpuActive);
      if (i >= highlighted.size()) {
        highlighted.resize(teamPlayers.size(), false);
      }
      if (highlighted.at(i) != shouldHighlight) {
        avatars.at(i)->LoadImage(MinimapAvatarSprite(t, shouldHighlight));
        highlighted.at(i) = shouldHighlight;
      }
    }
  }
}

}  // namespace blunted
