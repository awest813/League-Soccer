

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

// Converts a screen-pixel length to the window-relative percent the GUI expects.
// Width and height use different divisors because the GUI scales width by the
// canvas width and height by the canvas height (anisotropic); feeding a square
// pixel size through both keeps the marker square on screen.
float Gui2Radar::PercentWidth(float pixels) const {
  return (screenWidthPx > 0) ? pixels * 100.0f / screenWidthPx : 0.0f;
}
float Gui2Radar::PercentHeight(float pixels) const {
  return (screenHeightPx > 0) ? pixels * 100.0f / screenHeightPx : 0.0f;
}

// Computes the entire minimap in screen pixels, then converts the background
// rectangle to window-percent purely at the GUI boundary. screenGeom is the single
// source of truth: the background fills its rectangle and every marker is placed
// through the same WorldToScreenPixels transform, so background and markers share
// one coordinate system and can never drift apart.
void Gui2Radar::ApplyLayout() {
  screenWidthPx = windowManager->GetWindowWidthPixels();
  screenHeightPx = windowManager->GetWindowHeightPixels();
  screenGeom = ComputeMinimapScreenGeometry(screenWidthPx, screenHeightPx, position, orientation,
                                            sizePercent);

  // The radar container wraps the background rectangle exactly; the background is
  // a child at (0,0) sized to fill it.
  const float bgWPercent = PercentWidth(screenGeom.BackgroundW);
  const float bgHPercent = PercentHeight(screenGeom.BackgroundH);
  this->SetPosition(PercentWidth(screenGeom.BackgroundX), PercentHeight(screenGeom.BackgroundY));
  this->SetSize(bgWPercent, bgHPercent);
  bg->SetPosition(0.0f, 0.0f);
  bg->SetSize(bgWPercent, bgHPercent);
  bg->SetRotationDeg(orientation == e_MinimapOrientation::Vertical
                          ? kMinimapVerticalRotationDeg
                          : 0.0f);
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
