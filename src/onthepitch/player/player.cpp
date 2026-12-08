// Copyright 2019 Google LLC & Bastiaan Konings
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//     http://www.apache.org/licenses/LICENSE-2.0
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "player.hpp"

#include <algorithm>
#include <cmath>

#include "../../main.hpp"
#include "../../utils.hpp"
#include "../camerapresets.hpp"
#include "../gameplaytuning.hpp"
#include "../match.hpp"
#include "../team.hpp"
#include "base/geometry/triangle.hpp"
#include "controller/elizacontroller.hpp"
#include "controller/strategies/strategy.hpp"
#include "utils/localization.hpp"

Player::Player(Team* team, PlayerData* playerData)
    : PlayerBase(team->GetMatch(), playerData), team(team) {
  menuTask = GetMenuTask();
  hasPossession = false;
  hasBestPossession = false;
  hasUniquePossession = false;
  possessionDuration_ms = 0;
  timeNeededToGetToBall_ms = 1000;
  timeNeededToGetToBall_optimistic_ms = 1000;
  timeNeededToGetToBall_previous_ms = 1000;
  SetDesiredTimeToBall_ms(0);
  manMarkingID = -1;
  buf_nameCaption = "...";
  indicatorScale = 1.0f;
  buf_debugCaption = "debug";
  nameCaption = nullptr;
  debugCaption = nullptr;

  triggerControlledBallCollision = false;

  tacticalSituation.forwardSpaceRating = 0;
  tacticalSituation.toGoalSpaceRating = 0;
  tacticalSituation.spaceRating = 0;

  cards = 0;

  cardEffectiveTime_ms = 0;
}

Player::~Player() {
  if (Verbose())
    printf("exiting player.. ");
  if (nameCaption)
    menuTask->GetWindowManager()->MarkForDeletion(nameCaption);
  if (debugCaption)
    menuTask->GetWindowManager()->MarkForDeletion(debugCaption);
  menuTask.reset();
  if (Verbose())
    printf("done\n");
}

Humanoid* Player::CastHumanoid() {
  return static_cast<Humanoid*>(humanoid);
}

ElizaController* Player::CastController() {
  return static_cast<ElizaController*>(controller);
}

int Player::GetTeamID() const {
  return team->GetID();
}

Team* Player::GetTeam() {
  return team;
}

void Player::Activate(boost::intrusive_ptr<Node> humanoidSourceNode,
                      boost::intrusive_ptr<Node> fullbodySourceNode,
                      std::map<Vector3, Vector3>& colorCoords,
                      boost::intrusive_ptr<Resource<Surface>> kit,
                      std::shared_ptr<AnimCollection> animCollection) {
  assert(!isActive);

  isActive = true;

  humanoid = new Humanoid(this, humanoidSourceNode, fullbodySourceNode, colorCoords, animCollection,
                          GetTeam()->GetSceneNode(), kit, GetTeam()->GetID());

  controller = new ElizaController(match);
  CastController()->SetPlayer(this);
  CastController()->LoadStrategies();

  buf_nameCaptionShowCondition = false;
  buf_debugCaptionShowCondition = false;
  buf_humanControlledActiveCondition = false;
  if (GetDebugMode() != e_DebugMode_Off)
    buf_nameCaptionShowCondition = true;
  if (GetDebugMode() != e_DebugMode_Off)
    buf_debugCaptionShowCondition = true;

  nameCaption =
      new Gui2Caption(GetMenuTask()->GetWindowManager(), "game_player_name_" + int_to_str(id), 0, 0,
                      1, 2.0, playerData->GetLastName());
  nameCaption->SetTransparency(0.3f);
  GetMenuTask()->GetWindowManager()->GetRoot()->AddView(nameCaption);
  ApplyIndicatorFontSize();
  debugCaption = new Gui2Caption(GetMenuTask()->GetWindowManager(),
                                 "game_player_debug_" + int_to_str(id), 0, 0, 1, 1.6, "debug");
  GetMenuTask()->GetWindowManager()->GetRoot()->AddView(debugCaption);

  CastHumanoid()->ResetPosition(
      GetFormationEntry().position * 25 * Vector3(-team->GetSide(), -team->GetSide(), 0),
      Vector3(0));

  SetDynamicFormationEntry(GetFormationEntry());
}

void Player::Deactivate() {
  ResetSituation(GetPosition());

  menuTask->GetWindowManager()->MarkForDeletion(nameCaption);
  menuTask->GetWindowManager()->MarkForDeletion(debugCaption);
  nameCaption = nullptr;
  debugCaption = nullptr;

  if (team->IsHumanControlled(this->GetID())) {
    team->DeselectPlayer(this);  // don't want any humangamer to have control of this player anymore
  }

  PlayerBase::Deactivate();
}

FormationEntry Player::GetFormationEntry() {
  return team->GetFormationEntry(id);
}

bool Player::HasPossession() const {
  return hasPossession;
}

bool Player::HasBestPossession() const {
  return hasBestPossession;
}

bool Player::HasUniquePossession() const {
  return hasUniquePossession;
}

bool Player::AllowLastDitch(bool includingPossessionAmount) const {
  if (includingPossessionAmount && team->GetTeamPossessionAmount() < 1.0f)
    return true;  // why team possession amount and not player's? answer: because we don't have that
                  // info here (todo: fix that)
  return (GetTimeNeededToGetToBall_optimistic_ms() * 1.7f + 800 < GetTimeNeededToGetToBall_ms());
}

float Player::GetAverageVelocity(float timePeriod_sec) {
  assert((int)timePeriod_sec > 0);
  unsigned int logSize = positionHistoryPerSecond.size();
  if (logSize == 0)
    return 0;
  Vector3 prevPos;
  float totalDistance = 0;
  unsigned int count = 0;
  while (count <= (unsigned int)timePeriod_sec) {
    Vector3 pos = positionHistoryPerSecond.at(logSize - 1 - count);
    if (count > 0)
      totalDistance += (pos - prevPos).GetLength();
    count++;
    if (logSize - count == 0)
      break;
    prevPos = pos;
  }
  return totalDistance / timePeriod_sec;  // don't divide by count, since lack of entries should not
                                          // influence average
}

void Player::UpdatePossessionStats(bool onInterval) {
  if (!onInterval)
    return;

  timeNeededToGetToBall_previous_ms =
      timeNeededToGetToBall_ms;  // todo: this will fail to function as intended when this function
                                 // is ran multiple times consecutively

  // default
  timeNeededToGetToBall_ms =
      std::max(ballPredictionSize_ms,
               (unsigned int)(round((match->GetBall()->Predict(ballPredictionSize_ms - 10).Get2D() -
                                     (GetPosition() + GetMovement() * 0.2f))
                                        .GetLength() /
                                    (GetMaxVelocity() * 0.75f) * 1000)));
  timeNeededToGetToBall_optimistic_ms = timeNeededToGetToBall_ms;

  unsigned int startTime_ms = 0;
  if ((CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_ShortPass ||
       CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_LongPass ||
       CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_HighPass ||
       CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_Shot) &&
      !TouchPending()) {
    startTime_ms = 500;
  }

  bool refine = false;
  unsigned int timeStep_ms = 10;
  unsigned int previous_ms = 0;
  bool precise = (team->GetDesignatedTeamPossessionPlayer() == this) ? true : false;
  float previousDist = 0;  // debug
  for (unsigned int ms = startTime_ms; ms < ballPredictionSize_ms; ms += timeStep_ms) {
    if (match->GetBall()->Predict(ms).coords[2] < 1.5f) {
      TimeNeeded result = AI_GetTimeNeededForDistance_ms(GetPosition(), GetMovement(),
                                                         match->GetBall()->Predict(ms).Get2D(),
                                                         GetMaxVelocity(), precise, ms, GetDebug());
      unsigned int timeNeeded = result.usual_ms;
      unsigned int timeNeeded_optimistic = result.optimistic_ms;

      // // debug
      // if (GetDebug()) {
      //   float dist = (match->GetBall()->Predict(ms).Get2D() - GetPosition()).GetLength();
      //   if (dist > previousDist) {
      //     SetGreenDebugPilon(dudVec);
      //     SetYellowDebugPilon(dudVec + (match->GetBall()->Predict(ms).Get2D() -
      //     GetPosition()).GetNormalized(0) * dud); previousDist = 1000000;
      //   } else {
      //     previousDist = dist;
      //   }
      // }

      if (timeNeeded_optimistic <= ms) {
        if (ms < timeNeededToGetToBall_optimistic_ms)
          timeNeededToGetToBall_optimistic_ms = ms;
        // foundOptimisticTime = true;
        if (GetDebug()) {
          // SetRedDebugPilon(GetPosition() + Vector3(timeNeededToGetToBall_optimistic_ms / 100.0f,
          // 0.0f, 0.05f));
        }
      }

      if (timeNeeded <= ms) {
        // refinement round!
        if (!refine) {
          ms = previous_ms;
          timeStep_ms = 10;
          refine = true;
          // if (GetDebug()) printf("refining..\n");

          // found!
        } else {
          timeNeededToGetToBall_ms = ms;
          if (GetDebug()) {
            // printf("timestep: %i, resultRadius: %f, ballDistance: %f\n", timeStep_ms, dud,
            // (match->GetBall()->Predict(0) - GetPosition()).GetLength()); printf("time needed:
            // %u\n", timeNeededToGetToBall_ms); SetGreenDebugPilon(GetPosition() +
            // Vector3(timeNeededToGetToBall_ms / 100.0f, 0.0f, 0.0f)); printf("found!\n");
          }
          if (team->GetDesignatedTeamPossessionPlayer() == this && team->GetID() == 1) {
            // SetYellowDebugPilon(GetPosition() + Vector3(timeNeededToGetToBall_ms / 100.0f, 0.0f,
            // 0.0f));
          }
          break;
        }
      }
    }

    // refine timestep (optimisation)
    if (!refine) {
      float balldist = (GetPosition() - match->GetBall()->Predict(ms).Get2D()).GetLength() +
                       0.2f;  // add a little buffer
      float maxBallVelo = 50;
      // how long does it take for the ball at max velo to travel balldist?
      unsigned int timeToGo_ms = int(std::round((balldist / maxBallVelo) * 1000.0f));
      timeStep_ms = clamp(timeToGo_ms, 10, 500);
      // round to 10s
      timeStep_ms = int(std::floor(timeStep_ms / 10.0f)) * 10;
    } else
      timeStep_ms = 10;

    previous_ms = ms;
  }

  if (TouchAnim() && TouchPending()) {
    unsigned int animTimeToBall_ms = (CastHumanoid()->GetTouchFrame() - GetCurrentFrame()) * 10;
    timeNeededToGetToBall_ms = std::min(timeNeededToGetToBall_ms, animTimeToBall_ms);
    timeNeededToGetToBall_optimistic_ms = timeNeededToGetToBall_ms;
  }

  if (timeNeededToGetToBall_ms < defaultTouchOffset_ms) {
    // apply quantum mechanics on the scale of the very small ;)
    timeNeededToGetToBall_ms =
        NormalizedClamp(((GetPosition() + GetMovement() * (defaultTouchOffset_ms * 0.001)) -
                         match->GetBall()->Predict(defaultTouchOffset_ms).Get2D())
                            .GetLength(),
                        0.0f, 0.6f) *
        defaultTouchOffset_ms;
    timeNeededToGetToBall_optimistic_ms = timeNeededToGetToBall_ms;
  }

  if ((CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_ShortPass ||
       CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_LongPass ||
       CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_HighPass ||
       CastHumanoid()->GetCurrentFunctionType() == e_FunctionType_Shot) &&
      !TouchPending()) {
    hasPossession = false;
  } else {  // todo: shouldn't this be somewhere else?
    hasPossession = AI_HasPossession(match->GetBall(), this);
  }

  this->hasBestPossession =
      hasPossession && match->GetTeam(abs(team->GetID() - 1))->GetTimeNeededToGetToBall_ms() >
                           this->GetTimeNeededToGetToBall_ms();
  this->hasUniquePossession =
      hasPossession &&
      !match->GetTeam(abs(team->GetID() - 1))
           ->HasPossession();  // todo: this should be in a seperate function, to be called after
                               // the other team's timetoball function already ran.

  if (match->GetBallRetainer() == this) {
    timeNeededToGetToBall_ms = 1;
    timeNeededToGetToBall_optimistic_ms = 1;
    SetDesiredTimeToBall_ms(timeNeededToGetToBall_ms);
    hasPossession = true;
    hasBestPossession = true;
    hasUniquePossession = true;
  } else if (match->GetBallRetainer() != 0) {
    hasPossession = false;
    hasBestPossession = false;
    hasUniquePossession = false;
  }
}

float Player::GetClosestOpponentDistance() const {
  Player* opp = AI_GetClosestPlayer(match->GetTeam(abs(team->GetID() - 1)), GetPosition(), false);
  return opp->GetPosition().GetDistance(GetPosition());
}

void Player::Process() {
  // if (GetDebug()) SetGreenDebugPilon(GetPosition() + GetMovement());

  if (isActive) {
    desiredTimeToBall_ms = std::max(desiredTimeToBall_ms - 10, 0);

    if (externalController)
      externalController->Process();
    else
      CastController()->Process();

    if (match->IsInPlay()) {
      if (match->GetActualTime_ms() % 1000 == 0) {
        positionHistoryPerSecond.push_back(GetPosition());
        // if (GetDebug()) printf("average velo (5): %f, (50): %f\n", GetAverageVelocity(5),
        // GetAverageVelocity(50));
      }
      if (hasPossession)
        possessionDuration_ms += 10;
      else
        possessionDuration_ms = 0;
      if ((match->GetActualTime_ms() + GetID() * 10) % 100 == 0) {
        _CalculateTacticalSituation();
      }
    }

    Vector3 posBefore = CastHumanoid()->GetPosition();

    CastHumanoid()->Process();

    Vector3 posAfter = CastHumanoid()->GetPosition();

    float distance = (posAfter - posBefore).GetLength();
    const float fatigueWorkload = GameplayTuning::GetFatigueWorkloadFactor(
        (posAfter - posBefore).GetLength() * 100.0f, GetMaxVelocity(), hasPossession);
    fatigueFactorInv -= distance * 0.00003f * (2.0f - GetStaminaStat()) * fatigueWorkload *
                        (1.0f / match->GetMatchDurationFactor());
    fatigueFactorInv = clamp(fatigueFactorInv, 0.01f, 1.0f);
    // if (GetDebug() && match->GetActualTime_ms() % 1000 == 0) printf("fatigue: %f\n",
    // GetFatigueFactorInv());

    if (cards > 1 && cardEffectiveTime_ms <= match->GetActualTime_ms()) {
      SendOff();
    }

    /*
        if (HasPossession() && GetDebug()) {
          SetSmallDebugCircle1(GetPosition());
        } else if (GetDebug()) {
          SetSmallDebugCircle1(Vector3(0, 0, -100));
        }
    */
  }
}

void Player::PreparePutBuffers(unsigned long snapshotTime_ms) {
  PlayerBase::PreparePutBuffers(snapshotTime_ms);

  if (GetDebugMode() == e_DebugMode_Off) {
    buf_nameCaptionShowCondition = IsNameIndicatorActive();
  }
  // Snapshot the CPU-active distinction for the graphics thread (the minimap's
  // "On, except CPU" mode). Computed here on the game thread from live selection /
  // possession state, then published via FetchPutBuffers, exactly like the
  // indicator visibility above.
  buf_humanControlledActiveCondition = IsHumanControlledActive();
  e_PlayerColor playerColor = team->GetPlayerColor(id);
  switch (playerColor) {
    case e_PlayerColor_Green:
      buf_playerColor = Vector3(100, 255, 140);
      break;
    case e_PlayerColor_Red:
      buf_playerColor = Vector3(255, 110, 110);
      break;
    case e_PlayerColor_Blue:
      buf_playerColor = Vector3(100, 140, 255);
      break;
    case e_PlayerColor_Yellow:
      buf_playerColor = Vector3(255, 255, 60);
      break;
    case e_PlayerColor_Purple:
      buf_playerColor = Vector3(200, 80, 200);
      break;
    case e_PlayerColor_Default:
      buf_playerColor = Vector3(200, 200, 200);
      break;
  };

  std::string name = playerData->GetLastName();
  if (buf_debugCaptionShowCondition) {
    // name.append(" " + GetRoleName(GetDynamicFormationEntry().role));
    buf_debugCaption = GetRoleName(GetDynamicFormationEntry().role);
  }

  buf_nameCaption = name;

  if (GetExternalController()) {
    if (static_cast<HumanController*>(GetExternalController())->GetActionMode() == 1) {
      // buf_nameCaption += " X";
    } else if (static_cast<HumanController*>(GetExternalController())->GetActionMode() == 2) {
      // buf_nameCaption += " !";
      buf_playerColor =
          buf_playerColor * (std::sin(match->GetActualTime_ms() * 0.02f) * 0.3f + 0.7f);
    }

    // if (hasPossession) buf_nameCaption.append(" P");
  }
}

void Player::FetchPutBuffers(unsigned long putTime_ms) {
  PlayerBase::FetchPutBuffers(putTime_ms);

  fetchedbuf_nameCaptionShowCondition = buf_nameCaptionShowCondition;
  fetchedbuf_debugCaptionShowCondition = buf_debugCaptionShowCondition;
  fetchedbuf_humanControlledActiveCondition = buf_humanControlledActiveCondition;
  fetchedbuf_nameCaption = buf_nameCaption;
  fetchedbuf_debugCaption = buf_debugCaption;
  fetchedbuf_nameCaptionPos = buf_nameCaptionPos;
  fetchedbuf_debugCaptionPos = buf_debugCaptionPos;
  fetchedbuf_playerColor = buf_playerColor;
  fetchedbuf_debugCaptionColor = buf_debugCaptionColor;
}

float Player::IndicatorFontTargetScale() const {
  // Snap the stored percentage to the nearest supported step, so an out-of-range
  // or hand-edited config value still lands on one of the five discrete sizes.
  const float rawPercent = GetConfiguration()->GetReal("camera_player_indicator_font_size", 100.0f);
  const float percent = std::clamp(rawPercent, 100.0f, 300.0f);
  const int position =
      CameraPlayerIndicatorPositionFromPercent(std::round(percent / 50.0f) * 50.0f);
  return CameraPlayerIndicatorScale(position);
}

bool Player::IsNameIndicatorActive() const {
  if (GetDebugMode() != e_DebugMode_Off)
    return true;
  if (team->GetHumanGamerCount() == 0)
    return team->GetDesignatedTeamPossessionPlayer() == this;
  return team->IsHumanControlled(id);
}

bool Player::IsHumanControlledActive() const {
  // Only a team with no human gamers has a CPU-controlled active player: its
  // designated possession player (the very player whose name indicator the
  // possession fallback in IsNameIndicatorActive turns on). On a team with human
  // gamers every active player is human-controlled, so this is false -- the CPU
  // exception must never suppress a human-controlled player.
  if (team->GetHumanGamerCount() != 0)
    return false;
  return team->GetDesignatedTeamPossessionPlayer() == this;
}

void Player::ApplyIndicatorFontSize() {
  const float scale = IndicatorFontTargetScale();

  // Scale the above-player name caption about its top-left origin. Put2D centers
  // it on the cursor using the live w/h, so the enlarged text stays centered and
  // grows upward. At 100% (scale 1.0) the size is the original 1 x 2.0.
  if (nameCaption) {
    nameCaption->SetSize(scale, 2.0f * scale);
    nameCaption->Redraw();
  }
  indicatorScale = scale;
}

void Player::Put2D() {
  if (GetDebugMode() == e_DebugMode_AI) {
    if (GetManMarkingID() != -1 && team->GetID() == 1) {
      //      Vector3 p1 = GetProjectedCoord(GetGeomPosition().Get2D(), match->GetCamera());
      //      Vector3 p2 =
      //      GetProjectedCoord(match->GetPlayer(GetManMarkingID())->GetGeomPosition().Get2D(),
      //      match->GetCamera());
      Vector3 color;
      if (team->GetID() == 0)
        color = Vector3(255, 255, 255);
      else
        color = Vector3(225, 255, 225);

      int x1, y1, x2, y2;  //, dud1, dud2;
      //      GetMenuTask()->GetWindowManager()->GetCoordinates(p1.coords[0], p1.coords[1], 1, 1,
      //      x1, y1, dud1, dud2); GetMenuTask()->GetWindowManager()->GetCoordinates(p2.coords[0],
      //      p2.coords[1], 1, 1, x2, y2, dud1, dud2);

      GetDebugOverlayCoord(match, GetGeomPosition(), x1, y1);
      GetDebugOverlayCoord(match, match->GetPlayer(GetManMarkingID())->GetGeomPosition(), x2, y2);

      Line line;
      line.SetVertex(0, Vector3(x1, y1, 0));
      line.SetVertex(1, Vector3(x2, y2, 0));
      if (GetDebugOverlay()) {
        GetDebugOverlay()->DrawLine(line, color, 240);
      }

      /*
      Triangle triangle;
      triangle.SetVertex(0, Vector3(x1, y1, 0) + (Vector3(x2, y2, 0) - Vector3(x1, y1,
      0)).GetRotated2D(0.5 * pi).GetNormalized(0) * 4); triangle.SetVertex(1, Vector3(x1, y1, 0) +
      (Vector3(x2, y2, 0) - Vector3(x1, y1, 0)).GetRotated2D(-0.5 * pi).GetNormalized(0) * 4);
      triangle.SetVertex(2, Vector3(x2, y2, 0));
      GetDebugOverlay()->DrawTriangle(triangle, color, 180);
      */
    }
  }

  if (fetchedbuf_nameCaptionShowCondition) {
    // Pick up a live Player Indicator Font Size change from the camera page.
    if (std::fabs(IndicatorFontTargetScale() - indicatorScale) > 1e-4f)
      ApplyIndicatorFontSize();
    // Vector3 captionPos3D = fetchedbuf_nameCaptionPos;
    // Vector3 captionPos2D = GetProjectedCoord(captionPos3D, match->GetCamera());
    Vector3 captionPos3D =
        GetProjectedCoord(GetGeomPosition() + Vector3(0, 0.5f, 2.4f),
                          match->GetCamera());  // geom pos because in Put2D, we cannot access
                                                // normal class vars (because multithreading)
    float w, h;
    nameCaption->GetSize(w, h);
    nameCaption->SetColor(fetchedbuf_playerColor);
    nameCaption->SetOutlineColor(fetchedbuf_playerColor * 0.4f);

    // Draw an overhead triangle cursor pointing down at the player
    int cx, cy;
    GetDebugOverlayCoord(match, GetGeomPosition() + Vector3(0, 0, 2.1f), cx, cy);

    Triangle cursorTri;
    // Animate the cursor bobbing up and down slightly using match time
    float bobOffset = std::sin(match->GetActualTime_ms() * 0.01f) * 3.0f;
    cy -= (int)bobOffset;

    cursorTri.SetVertex(0, Vector3(cx - 7, cy - 12, 0));
    cursorTri.SetVertex(1, Vector3(cx + 7, cy - 12, 0));
    cursorTri.SetVertex(2, Vector3(cx, cy, 0));

    // Draw filled cursor and a subtle black outline
    if (GetDebugOverlay()) {
      GetDebugOverlay()->DrawTriangle(cursorTri, fetchedbuf_playerColor, 220);

      Line l1, l2, l3;
      l1.SetVertex(0, cursorTri.GetVertex(0));
      l1.SetVertex(1, cursorTri.GetVertex(1));
      l2.SetVertex(0, cursorTri.GetVertex(1));
      l2.SetVertex(1, cursorTri.GetVertex(2));
      l3.SetVertex(0, cursorTri.GetVertex(2));
      l3.SetVertex(1, cursorTri.GetVertex(0));
      GetDebugOverlay()->DrawLine(l1, Vector3(0, 0, 0), 220);
      GetDebugOverlay()->DrawLine(l2, Vector3(0, 0, 0), 220);
      GetDebugOverlay()->DrawLine(l3, Vector3(0, 0, 0), 220);
    }

    // Place the name caption slightly above the bobbing cursor
    nameCaption->SetPosition(cx - w * 0.5f, cy - 16 - h);

    nameCaption->SetCaption(fetchedbuf_nameCaption);
    nameCaption->Show();
  } else {
    nameCaption->Hide();
  }

  if (fetchedbuf_debugCaptionShowCondition) {
    Vector3 captionPos3D =
        GetProjectedCoord(GetGeomPosition() + Vector3(0, 0.3f, 2.0f), match->GetCamera());
    float w, h;
    debugCaption->GetSize(w, h);
    debugCaption->SetPosition(captionPos3D.coords[0] - w * 0.5f, captionPos3D.coords[1] - h);
    // printf("%s\n", fetchedbuf_debugCaption.c_str());
    debugCaption->SetCaption(fetchedbuf_debugCaption);
    debugCaption->SetColor(fetchedbuf_debugCaptionColor);
    debugCaption->Show();
  } else {
    debugCaption->Hide();
  }
}

void Player::Hide2D() {
  if (fetchedbuf_nameCaptionShowCondition) {
    assert(nameCaption);
    nameCaption->Hide();
  }
  if (fetchedbuf_debugCaptionShowCondition) {
    assert(debugCaption);
    debugCaption->Hide();
  }
}

void Player::SendOff() {
  std::string message = playerData->GetLastName() + " - " +
                        Localization::GetInstance().Translate("ingame_red_card") + "!";
  match->SpamMessage(message);

  Deactivate();

  if (GetFormationEntry().role == e_PlayerRole_GK) {
    FormationEntry entry = GetFormationEntry();
    std::vector<Player*> activePlayers;
    team->GetActivePlayers(activePlayers);
    assert(activePlayers.size() > 0);
    int newGoalieID = (*activePlayers.begin())->GetID();
    team->SetFormationEntry(newGoalieID, entry);
  }

  std::vector<Player*> activePlayers;
  team->GetActivePlayers(activePlayers);
  int remainingPlayers = activePlayers.size();
  if (remainingPlayers <= 6) {
    // Too many red cards: the match is abandoned and awarded to the opponent,
    // 3-0 or the current margin if that is better for them (IFAB Law 3).
    MatchData* matchData = match->GetMatchData();
    const int forfeitingTeamID = team->GetID();
    const int opponentTeamID = 1 - forfeitingTeamID;
    matchData->SetGoalCount(opponentTeamID, std::max(3, matchData->GetGoalCount(opponentTeamID)));
    matchData->SetGoalCount(forfeitingTeamID, 0);
    match->GameOver();
  }
}

float Player::GetStaminaStat() const {
  return playerData->GetStat("physical_stamina");
}

float Player::GetStat(const char* name) const {
  // if (team->GetHumanGamerCount() != 0) return 1.0f;

  float multiplier = 1.0f;
  // if (team->GetID() == 0) multiplier = 0.5f; else multiplier = 1.0f;
  if (team->GetHumanGamerCount() == 0)
    multiplier = 0.3f + 0.7f * team->GetMatch()->GetMatchDifficulty();
  multiplier *=
      0.7f +
      0.3f * GetFatigueFactorInv();  // todo: some stats are more affected by fatigue than others
  // injury reduces all stats by up to 40%
  multiplier *= 1.0f - injuryLevel * 0.4f;
  // if (GetExternalController()) printf("stat %s: %f\n", name, playerData->GetStat(name));
  // if (GetDebug()) printf("stat %s == %f\n", name, playerData->GetStat(name) * multiplier);

  if (playerData->GetStat(name) == 0.0f)
    printf("NULLSTAT: name: %s\n", name);
  // printf("stat %s: %f * %f\n", name, playerData->GetStat(name), multiplier);
  return playerData->GetStat(name) * multiplier;
}

void Player::ResetSituation(const Vector3& focusPos) {
  PlayerBase::ResetSituation(focusPos);

  hasPossession = false;
  hasBestPossession = false;
  hasUniquePossession = false;
  possessionDuration_ms = 0;
  timeNeededToGetToBall_ms = 1000;
  timeNeededToGetToBall_optimistic_ms = 1000;
  SetDesiredTimeToBall_ms(0);
  manMarkingID = -1;

  triggerControlledBallCollision = false;

  tacticalSituation.forwardSpaceRating = 0;
  tacticalSituation.toGoalSpaceRating = 0;
  tacticalSituation.spaceRating = 0;
}

void Player::_CalculateTacticalSituation() {
  const MentalImage* mentalImage =
      static_cast<PlayerController*>(GetController())->GetMentalImage();
  assert(mentalImage);
  assert(IsActive());

  // calculate how free the path forward is
  float time_sec = 0.5f;
  Vector3 checkPos = GetPosition() + Vector3(-team->GetSide(), 0, 0) * sprintVelocity * time_sec;
  tacticalSituation.forwardSpaceRating = AI_CalculateFreeSpace(
      match, mentalImage, team->GetID(), checkPos, 5.0f, time_sec, true);  // FREESPACE :D :D

  // calculate the amount of space this player has
  // tacticalSituation.spaceRating = AI_CalculatePersonalFreeSpace(match, mentalImage,
  // this, 8.0f, 8.0f, 0.2f);
  time_sec = 0.1f;
  checkPos = GetPosition() + GetMovement() * time_sec;
  tacticalSituation.spaceRating = AI_CalculateFreeSpace(match, mentalImage, team->GetID(), checkPos,
                                                        5.0f, time_sec, true);  // FREESPACE :D :D

  // distance to opponent goal 0 .. 1 == farthest .. closest
  tacticalSituation.forwardRating =
      1.0f - clamp((Vector3(pitchHalfW * -team->GetSide(), 0, 0) - GetPosition()).GetLength() /
                       (pitchHalfW * 2.0f),
                   0.0f, 1.0f);
  tacticalSituation.forwardRating = std::pow(tacticalSituation.forwardRating,
                                             1.5f);  // more important when close to goal
}
