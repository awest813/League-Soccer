#include "playerhud.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "../../data/playerdata.hpp"
#include "../../main.hpp"
#include "../../onthepitch/camerapresets.hpp"
#include "../../onthepitch/humangamer.hpp"
#include "../../onthepitch/match.hpp"
#include "../../onthepitch/player/controller/humancontroller.hpp"
#include "../../onthepitch/player/player.hpp"
#include "../../onthepitch/team.hpp"
#include "utils/gui2/windowmanager.hpp"

using namespace blunted;

Gui2PlayerHUD::Gui2PlayerHUD(Gui2WindowManager* windowManager, Match* match)
    : Gui2View(windowManager, "player_hud", 0, 0, 100, 100), match(match) {
  Vector3 textColor = 255;
  Vector3 textOutlineColor = 0;
  indicatorScale = 1.0f;

  // Translucent backing plates
  for (int t = 0; t < 2; t++) {
    const float bgX = (t == 0) ? 1.5f : 73.5f;
    hudBackingImage[t] =
        new Gui2Image(windowManager, "hud_player" + int_to_str(t) + "_bg", bgX, 91.5f, 25.0f, 6.2f);
    this->AddView(hudBackingImage[t]);
    hudBackingImage[t]->Show();

    boost::intrusive_ptr<Image2D> bgImg = hudBackingImage[t]->GetImage2D();
    if (bgImg) {
      Vector3 bgSize = bgImg->GetSize();
      int w = static_cast<int>(bgSize.coords[0]);
      int h = static_cast<int>(bgSize.coords[1]);
      if (w > 2 && h > 2) {
        bgImg->DrawRectangle(0, 0, w, h, Vector3(10, 16, 24), 160);
        bgImg->DrawRectangle(0, 0, w, 1, Vector3(60, 110, 160), 180);
        bgImg->DrawRectangle(0, h - 1, w, 1, Vector3(20, 30, 45), 220);
        bgImg->DrawRectangle(0, 0, 1, h, Vector3(40, 75, 110), 180);
        bgImg->DrawRectangle(w - 1, 0, 1, h, Vector3(40, 75, 110), 180);
        bgImg->OnChange();
      }
    }
  }

  // Left Player Panel (Team 0)
  roleCaption[0] = new Gui2Caption(windowManager, "hud_player0_role", 2.2f, 92.2f, 4.5f, 2.8f, "");
  roleCaption[0]->SetColor(Vector3(200, 200, 200));
  roleCaption[0]->SetOutlineColor(textOutlineColor);
  this->AddView(roleCaption[0]);
  roleCaption[0]->Show();

  playerNameCaption[0] =
      new Gui2Caption(windowManager, "hud_player0_name", 6.8f, 92.2f, 15.2f, 2.8f, "");
  playerNameCaption[0]->SetColor(textColor);
  playerNameCaption[0]->SetOutlineColor(textOutlineColor);
  this->AddView(playerNameCaption[0]);
  playerNameCaption[0]->Show();

  conditionCaption[0] =
      new Gui2Caption(windowManager, "hud_player0_cond", 22.0f, 92.2f, 3.8f, 2.8f, "");
  conditionCaption[0]->SetOutlineColor(textOutlineColor);
  this->AddView(conditionCaption[0]);
  conditionCaption[0]->Show();

  staminaImage[0] = new Gui2Image(windowManager, "hud_player0_stm", 2.2f, 95.3f, 23.6f, 1.6f);
  this->AddView(staminaImage[0]);
  staminaImage[0]->Show();

  powerGaugeImage[0] = new Gui2Image(windowManager, "hud_player0_power", 2.2f, 89.2f, 23.6f, 1.5f);
  this->AddView(powerGaugeImage[0]);
  powerGaugeImage[0]->Hide();

  // Right Player Panel (Team 1)
  roleCaption[1] = new Gui2Caption(windowManager, "hud_player1_role", 74.2f, 92.2f, 4.5f, 2.8f, "");
  roleCaption[1]->SetColor(Vector3(200, 200, 200));
  roleCaption[1]->SetOutlineColor(textOutlineColor);
  this->AddView(roleCaption[1]);
  roleCaption[1]->Show();

  playerNameCaption[1] =
      new Gui2Caption(windowManager, "hud_player1_name", 78.8f, 92.2f, 15.2f, 2.8f, "");
  playerNameCaption[1]->SetColor(textColor);
  playerNameCaption[1]->SetOutlineColor(textOutlineColor);
  this->AddView(playerNameCaption[1]);
  playerNameCaption[1]->Show();

  conditionCaption[1] =
      new Gui2Caption(windowManager, "hud_player1_cond", 94.0f, 92.2f, 3.8f, 2.8f, "");
  conditionCaption[1]->SetOutlineColor(textOutlineColor);
  this->AddView(conditionCaption[1]);
  conditionCaption[1]->Show();

  staminaImage[1] = new Gui2Image(windowManager, "hud_player1_stm", 74.2f, 95.3f, 23.6f, 1.6f);
  this->AddView(staminaImage[1]);
  staminaImage[1]->Show();

  powerGaugeImage[1] = new Gui2Image(windowManager, "hud_player1_power", 74.2f, 89.2f, 23.6f, 1.5f);
  this->AddView(powerGaugeImage[1]);
  powerGaugeImage[1]->Hide();

  for (int i = 0; i < 2; i++) {
    lastStamina[i] = -1.0f;
    lastPowerGauge[i] = -1.0f;
  }

  ReloadIndicatorScale();

  this->Show();
}

Gui2PlayerHUD::~Gui2PlayerHUD() {}

float Gui2PlayerHUD::ReadHudIndicatorPercent() const {
  return ResolveCameraHudIndicatorPercent(
      GetConfiguration()->Exists("camera_hud_player_indicator_font_size"),
      GetConfiguration()->GetReal("camera_hud_player_indicator_font_size", 100.0f),
      GetConfiguration()->Exists(kCameraIndicatorFontSizeLegacyKey),
      GetConfiguration()->GetReal(kCameraIndicatorFontSizeLegacyKey, 100.0f));
}

void Gui2PlayerHUD::ReloadIndicatorScale() {
  const int position = CameraHudIndicatorPositionFromPercent(ReadHudIndicatorPercent());
  const float scale = CameraHudIndicatorScale(position);

  // Grow each name caption in place to fit the larger text. Each slot keeps its
  // OWN x (home ~6.8, away ~78.8) and y (92.2), read back from the caption, so
  // the away name is never moved into the home slot (a regression that made both
  // names overlap on the left). At 100% (scale 1.0) this restores the exact
  // original geometry, so the default is unchanged. The caption box keeps its
  // original bottom edge while its height grows upward; because the glyph is
  // vertically centered inside the box, that alone would push the enlarged text
  // up by half the growth. Nudge the box down by kIndicatorVerticalAlignment *
  // the glyph-height growth (~35%, within the requested 30-40%) so the enlarged
  // text stays roughly on the original baseline instead of floating above it.
  for (int t = 0; t < 2; t++) {
    constexpr float kBaseWidth = 15.2f;
    constexpr float kBaseHeight = 2.8f;
    constexpr float kIndicatorVerticalAlignment = 0.35f;

    float baseX = 0.0f;
    float baseY = 0.0f;
    playerNameCaption[t]->GetPosition(baseX, baseY);

    const float newHeight = kBaseHeight * scale;
    const float newWidth = kBaseWidth * scale;
    const float newTop = baseY - kIndicatorVerticalAlignment * (newHeight - kBaseHeight);
    playerNameCaption[t]->SetPosition(baseX, newTop);
    playerNameCaption[t]->SetSize(newWidth, newHeight);
    playerNameCaption[t]->Redraw();
  }

  indicatorScale = scale;
}

void Gui2PlayerHUD::Put() {
  if (!match)
    return;

  // Pick up a live HUD player-indicator font-size change from the camera page.
  const int position = CameraHudIndicatorPositionFromPercent(ReadHudIndicatorPercent());
  if (std::fabs(CameraHudIndicatorScale(position) - indicatorScale) > 1e-4f)
    ReloadIndicatorScale();

  // Query human or designated player for Team 0 & Team 1
  for (int t = 0; t < 2; t++) {
    Team* team = match->GetTeam(t);
    if (!team)
      continue;

    Player* activePlayer = nullptr;
    const std::vector<HumanGamer*>& gamers = team->GetHumanGamers();
    if (!gamers.empty() && gamers[0]->GetSelectedPlayerID() >= 0) {
      activePlayer = team->GetPlayer(gamers[0]->GetSelectedPlayerID());
    }
    if (!activePlayer) {
      activePlayer = team->GetDesignatedTeamPossessionPlayer();
    }
    if (!activePlayer) {
      activePlayer = team->GetLastTouchPlayer();
    }

    auto drawBar = [](boost::intrusive_ptr<Image2D>& img, float factor, const Vector3& color) {
      if (!img)
        return;
      Vector3 imgSize = img->GetSize();
      int w = static_cast<int>(imgSize.coords[0]);
      int h = static_cast<int>(imgSize.coords[1]);
      if (w > 2 && h > 2) {
        // Clear background
        img->DrawRectangle(0, 0, w, h, Vector3(20, 20, 20), 160);

        // Draw inner fill with a slight vertical gradient for a glossy look
        int fillW = static_cast<int>(factor * (w - 2));
        if (fillW > 0) {
          for (int y = 1; y < h - 1; y++) {
            float dist = std::abs((float)y - (h / 2.0f)) / (h / 2.0f);
            float brightness = 0.6f + 0.4f * (1.0f - dist);  // Brighter in the middle
            Vector3 rowColor = color * brightness;
            img->DrawRectangle(1, y, fillW, 1, rowColor, 220);
          }
        }

        // Borders (Inner Bevel)
        img->DrawRectangle(0, 0, w, 1, Vector3(0, 0, 0), 200);      // Top
        img->DrawRectangle(0, h - 1, w, 1, Vector3(0, 0, 0), 250);  // Bottom
        img->DrawRectangle(0, 0, 1, h, Vector3(0, 0, 0), 250);      // Left
        img->DrawRectangle(w - 1, 0, 1, h, Vector3(0, 0, 0), 200);  // Right

        img->OnChange();
      }
    };

    if (activePlayer && activePlayer->GetPlayerData()) {
      PlayerData* pd = activePlayer->GetPlayerData();
      std::string name = pd->GetLastName();
      if (name != lastPlayerName[t]) {
        playerNameCaption[t]->SetCaption(name);
        lastPlayerName[t] = name;
      }

      std::string role = "[" + pd->GetRoleName() + "]";
      if (role != lastRole[t]) {
        roleCaption[t]->SetCaption(role);
        lastRole[t] = role;
      }

      std::string condSym = pd->GetConditionSymbol();
      if (condSym != lastCondition[t]) {
        conditionCaption[t]->SetCaption(condSym);
        conditionCaption[t]->SetColor(pd->GetConditionColor());
        lastCondition[t] = condSym;
      }

      float stamina = activePlayer->GetFatigueFactorInv();
      if (std::fabs(stamina - lastStamina[t]) > 0.02f) {
        boost::intrusive_ptr<Image2D> stmImg = staminaImage[t]->GetImage2D();
        Vector3 color;
        if (stamina >= 0.50f) {
          color = Vector3(70, 220, 70);  // Green
        } else if (stamina >= 0.25f) {
          color = Vector3(240, 195, 40);  // Yellow
        } else {
          color = Vector3(225, 45, 45);  // Red
        }
        drawBar(stmImg, stamina, color);
        lastStamina[t] = stamina;
      }
    }

    // Update PES Power Gauge for human controller
    float gaugeFactor = 0.0f;
    if (!gamers.empty() && gamers[0]->GetHumanController()) {
      HumanController* hc = dynamic_cast<HumanController*>(gamers[0]->GetHumanController());
      if (hc) {
        gaugeFactor = hc->GetGaugeFactor();
      }
    }
    if (gaugeFactor > 0.01f) {
      if (std::fabs(gaugeFactor - lastPowerGauge[t]) > 0.02f) {
        boost::intrusive_ptr<Image2D> pwrImg = powerGaugeImage[t]->GetImage2D();
        Vector3 color;
        if (gaugeFactor < 0.5f) {
          color = Vector3(50, 240, 50);  // Green
        } else if (gaugeFactor < 0.8f) {
          color = Vector3(240, 240, 50);  // Yellow
        } else {
          color = Vector3(255, 50, 50);  // Red
        }
        drawBar(pwrImg, gaugeFactor, color);
        lastPowerGauge[t] = gaugeFactor;
      }
      powerGaugeImage[t]->Show();
    } else {
      if (lastPowerGauge[t] > 0.01f) {
        powerGaugeImage[t]->Hide();
        lastPowerGauge[t] = 0.0f;
      }
    }
  }
}
