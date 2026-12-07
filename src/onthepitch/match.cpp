#include "match.hpp"

#include <algorithm>
#include <random>

#include "../main.hpp"
#include "AIsupport/AIfunctions.hpp"
#include "base/geometry/triangle.hpp"
#include "base/log.hpp"
#include "managers/resourcemanagerpool.hpp"
#include "matchclock.hpp"
#include "matchduration.hpp"
#include "menu/ingame/minimapsettings.hpp"
#include "menu/pagefactory.hpp"
#include "menu/startmatch/loadingmatch.hpp"
#include "player/playerofficial.hpp"
#include "proceduralpitch.hpp"
#include "scene/objectfactory.hpp"
#include "scene/objects/light.hpp"
#include "scene/resources/soundbuffer.hpp"
#include "utils/directoryparser.hpp"
#include "utils/localization.hpp"
#include "utils/splitgeometry.hpp"

namespace {

// Resolves the persisted minimap presentation settings, falling back to the
// historical defaults (bottom, 100%, horizontal) when the keys are absent or
// hold out-of-range values.
e_MinimapPosition ResolveMinimapPosition() {
  if (!GetConfiguration()->Exists(kMinimapPositionKey))
    return e_Default_MinimapPosition;
  return SanitizeMinimapPosition(GetConfiguration()->Get(kMinimapPositionKey));
}

int ResolveMinimapSizePercent() {
  return SanitizeMinimapSize(GetConfiguration()->GetInt(kMinimapSizeKey, _default_MinimapSize));
}

e_MinimapOrientation ResolveMinimapOrientation() {
  if (!GetConfiguration()->Exists(kMinimapOrientationKey))
    return e_Default_MinimapOrientation;
  return SanitizeMinimapOrientation(GetConfiguration()->Get(kMinimapOrientationKey));
}

e_MinimapHighlightMode ResolveMinimapHighlightMode() {
  if (!GetConfiguration()->Exists(kMinimapHighlightActiveKey))
    return e_Default_MinimapHighlightMode;
  return SanitizeMinimapHighlightMode(GetConfiguration()->Get(kMinimapHighlightActiveKey));
}

}  // namespace

const unsigned int replaySize_ms = 10000;
const unsigned int camPosSize = 150;           // 180; //130
// Player camera tuning (initial experimental defaults).
//   Turn delay: how long a body-facing direction must stay stable before the
//   camera commits to turning toward it. Every meaningful new direction
//   REPLACES the pending one and restarts this window, so rapid direction
//   changes never queue obsolete turns.
//   Yaw easing time-constant (seconds): the rendered yaw exponentially
//   approaches its target (frame-rate independent, never overshoots). Smaller =
//   snappier. The ball-tracking mode uses this directly; the ball-carrier mode
//   only re-targets after its one-second stability countdown expires.
const float kPlayerCamYawApproachSec = 0.25f;
//   Position/pitch follow smoothing time constant for the ordinary (non-switch)
//   follow; position is derived from the RENDERED yaw so it stays coherent.
const float kPlayerCamFollowSmoothSec = 0.12f;
//   Player-switch blend duration (manual and automatic), so a switch stays
//   responsive and does not wait on the ball-carrier stability countdown.
const float playerCamBlendDuration = 0.35f;
const float excitementEventDecayRate = 0.99f;  // per 10ms tick
const float crowdGainUpdateThreshold = 0.001f;

Match::Match(MatchData* matchData, const std::vector<IHIDevice*>& controllers)
    : matchData(matchData), controllers(controllers) {
  Log(e_Notice, "Match", "Match", "Starting Match");

  _positionLogging = false;

  // shared ptr to menutask, because menutask shouldn't die before match does
  menuTask = GetMenuTask();

  iterations.SetData(0);
  actualTime_ms = 0;
  buf_matchTime_ms = 0;
  buf_actualTime_ms = 0;
  goalScoredTimer = 0;

  replayState->dirty = false;

  resetNetting = false;
  nettingHasChanged = false;

  matchDurationMinutes = kDefaultMatchDurationMinutes;
  if (GetConfiguration()->Exists("match_duration_minutes")) {
    matchDurationMinutes =
        GetConfiguration()->GetReal("match_duration_minutes", kDefaultMatchDurationMinutes);
  } else {
    matchDurationMinutes = MatchDurationMinutesFromLegacySlider(
        GetConfiguration()->GetReal("match_duration", _default_MatchDuration));
  }
  matchDurationFactor = MatchDurationFactorFromMinutes(matchDurationMinutes);
  matchTimeScale = std::max(1.0f, GetConfiguration()->GetReal("menu_smoke_match_time_scale", 1.0f));
  matchDifficulty = GetConfiguration()->GetReal("match_difficulty", _default_Difficulty);

  Log(e_Notice, "Match", "Match", "Creating dynamicNode");

  dynamicNode = boost::intrusive_ptr<Node>(new Node("dynamicNode"));
  GetScene3D()->AddNode(dynamicNode);

  Log(e_Notice, "Match", "Match", "Adding debugpilons");

  dynamicNode->AddObject(GetGreenDebugPilon());
  dynamicNode->AddObject(GetBlueDebugPilon());
  dynamicNode->AddObject(GetYellowDebugPilon());
  dynamicNode->AddObject(GetRedDebugPilon());
  dynamicNode->AddObject(GetSmallDebugCircle1());
  dynamicNode->AddObject(GetSmallDebugCircle2());
  dynamicNode->AddObject(GetLargeDebugCircle());

  // ball

  Log(e_Notice, "Match", "Match", "Creating a ball");

  ball = std::make_unique<Ball>(this);

  // animation database

  Log(e_Notice, "Match", "Match", "Loading player animations");

  anims = std::shared_ptr<AnimCollection>(new AnimCollection(GetScene3D()));
  anims->Load("media/animations");

  // cache animation positions

  Log(e_Notice, "Match", "Match", "Caching animation positions");

  const std::vector<Animation*>& animationsTmp = anims->GetAnimations();
  for (unsigned int i = 0; i < animationsTmp.size(); i++) {
    std::vector<Vector3> positions;
    Animation* someAnim = animationsTmp.at(i);
    Quaternion dud;
    Vector3 position;
    // printf("name: %s\n", someAnim->GetName().c_str());
    for (int frame = 0; frame < someAnim->GetFrameCount(); frame++) {
      someAnim->GetKeyFrame("player", frame, dud, position, false, true);
      position.coords[2] = 0.0f;
      positions.push_back(position);
      // position.Print();
    }
    // printf("\n");
    animPositionCache.insert(std::pair<Animation*, std::vector<Vector3>>(someAnim, positions));
  }

  // full body model template

  Log(e_Notice, "Match", "Match", "Loading fullbody object");

  ObjectLoader loader;
  fullbodyNode = loader.LoadObject(GetScene3D(), "media/objects/players/fullbody.object");

  Log(e_Notice, "Match", "Match", "Fullbody object: getting vertex colors");

  GetVertexColors(colorCoords);

  designatedPossessionPlayer = 0;

  // teams

  Log(e_Notice, "Match", "Match", "Creating teams/players");

  assert(matchData != 0);

  teams[0] = nullptr;
  teams[1] = nullptr;
  teams[0] = std::make_unique<Team>(0, this, matchData->GetTeamData(0));
  teams[1] = std::make_unique<Team>(1, this, matchData->GetTeamData(1));
  // Home wears the chosen kit; away switches kits if its own would clash.
  const int homeKit = GetMenuTask()->GetTeamKitNum(0);
  int awayKit = GetMenuTask()->GetTeamKitNum(1);
  kitclash::Colour homeShirt, away1, away2;
  if (teams[0]->GetShirtColour(homeKit, homeShirt)) {
    const bool hasAway1 = teams[1]->GetShirtColour(1, away1);
    const bool hasAway2 = teams[1]->GetShirtColour(2, away2);
    const int chosen = kitclash::ChooseAwayKit(homeShirt, hasAway1 ? &away1 : nullptr,
                                               hasAway2 ? &away2 : nullptr, awayKit);
    if (chosen != awayKit)
      Log(e_Notice, "Match", "Match", "Away kit clashes with the home shirt; switching kits");
    awayKit = chosen;
  }
  teams[0]->SetInitialKitNumber(homeKit);
  teams[1]->SetInitialKitNumber(awayKit);
  teams[0]->InitPlayers(fullbodyNode, colorCoords);
  teams[1]->InitPlayers(fullbodyNode, colorCoords);

  std::vector<Player*> activePlayers;
  teams[0]->GetActivePlayers(activePlayers);
  designatedPossessionPlayer = activePlayers.at(0);
  ballRetainer = 0;

  // officials

  Log(e_Notice, "Match", "Match", "Creating referee/linesmen models");

  std::string kitFilename = "media/objects/players/textures/referee_kit.png";
  boost::intrusive_ptr<Resource<Surface>> kit = ResourceManagerPool::GetInstance()
                                                    .GetManager<Surface>(e_ResourceType_Surface)
                                                    ->Fetch(kitFilename);
  officials = std::make_unique<Officials>(this, fullbodyNode, colorCoords, kit, anims);

  dynamicNode->AddObject(officials->GetYellowCardGeom());
  dynamicNode->AddObject(officials->GetRedCardGeom());

  // camera

  Log(e_Notice, "Match", "Match", "Creating camera objects");

  camera = boost::static_pointer_cast<Camera>(
      ObjectFactory::GetInstance().CreateObject("camera", e_ObjectType_Camera));
  GetScene3D()->CreateSystemObjects(camera);
  camera->Init();

  audioReceiver = boost::static_pointer_cast<AudioReceiver>(
      ObjectFactory::GetInstance().CreateObject("audioreceiver", e_ObjectType_AudioReceiver));
  GetScene3D()->CreateSystemObjects(audioReceiver);
  audioReceiver->Init();

  camera->SetFOV(25);
  cameraNode = boost::intrusive_ptr<Node>(new Node("cameraNode"));
  cameraNode->AddObject(camera);
  cameraNode->AddObject(audioReceiver);
  cameraNode->SetPosition(Vector3(40, 0, 100));
  GetDynamicNode()->AddNode(cameraNode);

  cameraUserZoom = GetConfiguration()->GetReal("camera_zoom", _default_CameraZoom);
  cameraUserHeight = GetConfiguration()->GetReal("camera_height", _default_CameraHeight);
  cameraUserFOV = GetConfiguration()->GetReal("camera_fov", _default_CameraFOV);
  cameraUserAngleFactor =
      GetConfiguration()->GetReal("camera_anglefactor", _default_CameraAngleFactor);
  cameraPerspective = SanitizeCameraPerspective(
      GetConfiguration()->GetInt("camera_perspective", _default_CameraPerspective));
  humanPlayerOpacityPercent = SanitizeHumanPlayerOpacity(
      GetConfiguration()->GetInt(kHumanPlayerOpacityKey, _default_HumanPlayerOpacity));
  playerCamTurnDelay_ms = SanitizePlayerCamTurnDelay(
      GetConfiguration()->GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay));
  playerCamShortTurnImmediate = SanitizePlayerCamShortTurnReaction(GetConfiguration()->GetInt(
      kPlayerCamShortTurnReactionKey, _default_PlayerCameraShortTurnReaction)) != 0;

  autoUpdateIngameCamera = true;

  // stadium

  Log(e_Notice, "Match", "Match", "Loading stadium");

  boost::intrusive_ptr<Node> tmpStadiumNode;
  if (!SuperDebug()) {
    tmpStadiumNode = loader.LoadObject(GetScene3D(), "media/objects/stadiums/test/test.object");
    RandomizeAdboards(tmpStadiumNode);
  }
  if (SuperDebug())
    tmpStadiumNode =
        loader.LoadObject(GetScene3D(), "media/objects/stadiums/test/pitchonly.object");
  std::list<boost::intrusive_ptr<Geometry>> stadiumGeoms;

  // split stadium geometry into multiple geometry objects, for more efficient culling
  tmpStadiumNode->GetObjects<Geometry>(e_ObjectType_Geometry, stadiumGeoms);
  assert(stadiumGeoms.size() != 0);

  stadiumNode = boost::intrusive_ptr<Node>(new Node("stadium"));

  std::list<boost::intrusive_ptr<Geometry>>::iterator iter = stadiumGeoms.begin();
  while (iter != stadiumGeoms.end()) {
    boost::intrusive_ptr<Node> tmpNode = SplitGeometry(GetScene3D(), *iter, 24);
    tmpNode->SetLocalMode(e_LocalMode_Absolute);
    stadiumNode->AddNode(tmpNode);

    iter++;
  }
  tmpStadiumNode->Exit();
  tmpStadiumNode.reset();

  stadiumNode->SetLocalMode(e_LocalMode_Absolute);
  GetScene3D()->AddNode(stadiumNode);

  // goal netting

  Log(e_Notice, "Match", "Match", "Preparing goal netting");

  goalsNode = loader.LoadObject(GetScene3D(), "media/objects/stadiums/goals.object");
  goalsNode->SetLocalMode(e_LocalMode_Absolute);
  GetScene3D()->AddNode(goalsNode);
  PrepareGoalNetting();

  // pitch

  Log(e_Notice, "Match", "Match", "Generating pitch");

  if (IsReleaseVersion()) {
    GeneratePitch(2048, 1024, 1024, 512, 2048, 1024);
  } else {
    GeneratePitch(1024, 512, 1024, 512, 2048, 1024);
  }

  // sun

  Log(e_Notice, "Match", "Match", "Loading sun object");

  sunNode = loader.LoadObject(GetScene3D(), "media/objects/lighting/generic.object");
  GetDynamicNode()->AddNode(sunNode);
  SetRandomSunParams();

  // human gamers

  Log(e_Notice, "Match", "Match", "Human gamer controller init");

  UpdateControllerSetup();

  // 12th man sound

  Log(e_Notice, "Match", "Match", "Loading crowd sounds");

  boost::intrusive_ptr<Resource<SoundBuffer>> soundBufferRes =
      ResourceManagerPool::GetInstance()
          .GetManager<SoundBuffer>(e_ResourceType_SoundBuffer)
          ->Fetch("media/sounds/crowd01.wav", true, true);
  crowd01 = boost::static_pointer_cast<Sound>(
      ObjectFactory::GetInstance().CreateObject("crowd01sound", e_ObjectType_Sound));
  GetScene3D()->CreateSystemObjects(crowd01);
  crowd01->SetSoundBuffer(soundBufferRes);
  crowd01->SetGain(0.0f);
  crowd01->SetLoop(true);
  crowd01->Poke(e_SystemType_Audio);
  GetScene3D()->AddObject(crowd01);

  soundBufferRes = ResourceManagerPool::GetInstance()
                       .GetManager<SoundBuffer>(e_ResourceType_SoundBuffer)
                       ->Fetch("media/sounds/crowd02.wav", true, true);
  crowd02 = boost::static_pointer_cast<Sound>(
      ObjectFactory::GetInstance().CreateObject("crowd02sound", e_ObjectType_Sound));
  GetScene3D()->CreateSystemObjects(crowd02);
  crowd02->SetSoundBuffer(soundBufferRes);
  crowd02->SetGain(0.0f);
  crowd02->SetLoop(true);
  crowd02->Poke(e_SystemType_Audio);
  GetScene3D()->AddObject(crowd02);

  // match params

  matchTime_ms = 0;
  matchTimeExact_ms = 0.0;
  pause = false;
  inPlay = false;
  inSetPiece = false;
  goalScored = false;
  ballIsInGoal = false;
  lastGoalTeamID = 0;
  for (unsigned int i = 0; i < e_TouchType_SIZE; i++) {
    lastTouchTeamIDs[i] = -1;
  }
  lastTouchTeamID = -1;
  lastGoalScorer = 0;
  bestPossessionTeamID = -1;
  SetMatchPhase(e_MatchPhase_PreMatch);

  gameSequenceInfo = GetScheduler()->GetTaskSequenceInfo("game");

  previousProcessTime_ms =
      EnvironmentManager::GetInstance().GetTime_ms() - gameSequenceInfo.startTime_ms;
  previousPutTime_ms =
      EnvironmentManager::GetInstance().GetTime_ms() - gameSequenceInfo.startTime_ms;
  timeSincePreviousProcess_ms = 0;
  timeSincePreviousPut_ms = 0;

  // everybody hates him, this poor bloke

  Log(e_Notice, "Match", "Match", "Creating referee functionality");

  referee = std::make_unique<Referee>(this);

  // GUI

  Log(e_Notice, "Match", "Match", "Creating GUI elements");

  Gui2Root* root = menuTask->GetWindowManager()->GetRoot();

  radar = std::make_unique<Gui2Radar>(
      menuTask->GetWindowManager(), "game_radar", 0, 0, 1, 1, this,
      matchData->GetTeamData(0)->GetColor1(), matchData->GetTeamData(0)->GetColor2(),
      matchData->GetTeamData(1)->GetColor1(), matchData->GetTeamData(1)->GetColor2());
  radar->ApplySettings(ResolveMinimapPosition(), ResolveMinimapSizePercent(),
                       ResolveMinimapOrientation(), ResolveMinimapHighlightMode());
  root->AddView(radar.get());
  radar->Show();

  tacticsDebug = nullptr;
  if (1 == 2) {
    tacticsDebug = std::make_unique<Gui2TacticsDebug>(menuTask->GetWindowManager(),
                                                      "game_tacticsdebug", 22, 1.3f, 56, 26, this);
    root->AddView(tacticsDebug.get());
    tacticsDebug->Show();

    const TeamTactics& tactics = matchData->GetTeamData(0)->GetTactics();
    const map_Properties* userMods = tactics.userProperties.GetProperties();
    map_Properties::const_iterator tacIter = userMods->begin();
    int i = 0;
    while (tacIter != userMods->end()) {
      printf("adding tactical debug item %s (%s)\n", (*tacIter).first.c_str(),
             (*tacIter).second.c_str());
      Vector3 color(sin(i * 0.7f) * 0.5 + 0.5, cos(i * 0.9f) * 0.5 + 0.5,
                    sin(i * 1.1f) * 0.5 + 0.5);
      color = color.GetNormalized(0) * 255;
      color = color * 0.7f + Vector3(255, 255, 255) * 0.3f;
      Vector3 color1 = color * 0.6f;
      Vector3 color2 = color * 0.4f;
      Vector3 color3 = color * 1.0f;
      tacticsDebug->AddEntry((*tacIter).first, color1, color2, color3);
      tacIter++;
      i++;
    }
    tacticsDebug->Redraw();
  }

  scoreboard = std::make_unique<Gui2ScoreBoard>(menuTask->GetWindowManager(), this);
  root->AddView(scoreboard.get());
  scoreboard->Show();

  playerHUD = std::make_unique<Gui2PlayerHUD>(menuTask->GetWindowManager(), this);
  root->AddView(playerHUD.get());
  playerHUD->Show();

  statsOverlay = std::make_unique<Gui2StatsOverlay>(menuTask->GetWindowManager(), this);
  root->AddView(statsOverlay.get());
  statsOverlay->Hide();

  messageCaption =
      std::make_unique<Gui2Caption>(menuTask->GetWindowManager(), "game_messages", 0, 0, 80, 4, "");
  messageCaption->SetColor(Vector3(255, 255, 255));
  messageCaption->SetOutlineColor(Vector3(0, 0, 0));
  messageCaption->SetTransparency(0.0f);
  root->AddView(messageCaption.get());
  messageCaption->Hide();
  messageCaptionRemoveTime_ms = 0;

  // for usage in destructor
  scene3D = GetScene3D();

  // replays

  Log(e_Notice, "Match", "Match", "Initialising replay data array");

  std::list<boost::intrusive_ptr<Spatial>> spatials;
  GetReplaySpatials(spatials);

  std::list<boost::intrusive_ptr<Spatial>>::iterator spatialIter = spatials.begin();
  while (spatialIter != spatials.end()) {
    auto spatial = std::make_unique<ReplaySpatial>(GetReplaySize_ms() / 10);
    spatial->spatial = *spatialIter;
    replay.push_back(std::move(spatial));
    spatialIter++;
  }
  replayBallTouchesNetFrames =
      blunted::circular_buffer<ReplayBallTouchesNetFrame>(GetReplaySize_ms() / 10);

  excitement = 0.0f;
  excitementEventBoost = 0.0f;
  excitementEventTimer_ms = 0;
  crowdAmbientGain = 0.0f;
  crowdReactionGain = 0.0f;

  lastBodyBallCollisionTime_ms = 0;

  gameOver = false;
  gameOverSignalled = false;

  possessionSideHistory = std::make_unique<ValueHistory<float>>(6000);

  Log(e_Notice, "Match", "Match", "Done creating match!");

  // light test

  int maxTestLights = 0;
  if (maxTestLights > 0) {
    std::vector<boost::intrusive_ptr<Light>> lightTest(maxTestLights);
    for (int li = 0; li < maxTestLights; li++) {
      lightTest[li] = boost::static_pointer_cast<Light>(ObjectFactory::GetInstance().CreateObject(
          "testLight #" + int_to_str(li), e_ObjectType_Light));
      scene3D->CreateSystemObjects(lightTest[li]);
      lightTest[li]->SetShadow(false);
      lightTest[li]->SetType(e_LightType_Point);
      lightTest[li]->SetColor(Vector3(sin(li) * 0.5f + 0.5f, sin(li + 0.66f * pi) * 0.5f + 0.5f,
                                      sin(li * 1.33f * pi) * 0.5f + 0.5f));
      lightTest[li]->SetPosition(Vector3(sin(li / (float)maxTestLights * 2 * pi) * 40,
                                         cos(li / (float)maxTestLights * 2 * pi) * 30, 0.5f));
      lightTest[li]->SetRadius(8.0f);
      scene3D->AddObject(lightTest[li]);
    }
  }

  if (_positionLogging)
    positionLogFile.open("positions.log", std::ios::out);

  if (Verbose())
    printf("ready..\n");
  sig_OnCreatedMatch(this);
  if (Verbose())
    printf("set..\n");
  LoadingMatchPage* loadingMatchPage = static_cast<LoadingMatchPage*>(
      menuTask->GetWindowManager()->GetPageFactory()->GetMostRecentlyCreatedPage());
  loadingMatchPage->Close();
  if (Verbose())
    printf("loadingmatchpage closed\n");
}

Match::~Match() {}

void Match::Exit() {
  if (Verbose())
    printf("exiting match.. ");

  if (Verbose())
    printf("\nscene3D tree before match Exit():\n");
  if (Verbose())
    scene3D->PrintTree();

  possessionSideHistory.reset();

  anims.reset();
  teams[0]->Exit();
  teams[1]->Exit();
  teams[0].reset();
  teams[1].reset();
  officials.reset();
  ball.reset();
  referee.reset();
  delete matchData;
  menuTask->SetMatchData(nullptr);

  mentalImages.clear();

  fullbodyNode->Exit();

  fullbodyNode.reset();

  // Exit() removes messageCaption from the GUI view tree (root) and cleans up
  // its own children; reset() then deletes the Gui2Caption exactly once.
  // Without this, root's cascading Exit() (triggered below by menuTask.reset())
  // would delete it first, leaving this unique_ptr dangling and causing a
  // heap-use-after-free when Match's destructor runs.
  messageCaption->Exit();
  messageCaption.reset();

  // remove, don't delete, because main.cpp is owner
  GetDynamicNode()->RemoveObject(GetGreenDebugPilon());
  GetDynamicNode()->RemoveObject(GetBlueDebugPilon());
  GetDynamicNode()->RemoveObject(GetYellowDebugPilon());
  GetDynamicNode()->RemoveObject(GetRedDebugPilon());
  GetDynamicNode()->RemoveObject(GetSmallDebugCircle1());
  GetDynamicNode()->RemoveObject(GetSmallDebugCircle2());
  GetDynamicNode()->RemoveObject(GetLargeDebugCircle());

  scene3D->DeleteNode(GetDynamicNode());
  scene3D->DeleteNode(stadiumNode);
  scene3D->DeleteNode(goalsNode);

  audioReceiver.reset();

  scene3D->DeleteObject(crowd01);
  scene3D->DeleteObject(crowd02);

  radar->Exit();
  radar.reset();
  if (playerHUD) {
    playerHUD->Exit();
    playerHUD.reset();
  }
  if (tacticsDebug) {
    tacticsDebug->Exit();
    tacticsDebug.reset();
  }

  scoreboard->Exit();
  scoreboard.reset();

  statsOverlay->Exit();
  statsOverlay.reset();

  animPositionCache.clear();

  menuTask.reset();
  if (Verbose())
    printf("remaining tree (should be none):\n");
  if (Verbose())
    scene3D->PrintTree();
  if (Verbose())
    printf("done printing\n");

  if (Verbose())
    printf("done\n");

  /*
    if (missingAnims.size() > 0) {
      printf("*** MISSING ANIMS ***\n");
      std::sort(missingAnims.begin(), missingAnims.end());
      for (unsigned int i = 0; i < missingAnims.size(); i++) {
        //printf("[%i times] dir %f, %f, %f; velo %i; bodydir(abs) %f, %f, %f\n",
    missingAnims.at(i).timesMissed, missingAnims.at(i).outgoingDirection.coords[0],
    missingAnims.at(i).outgoingDirection.coords[1], missingAnims.at(i).outgoingDirection.coords[2],
    missingAnims.at(i).outgoingVelocity, missingAnims.at(i).outgoingBodyDirectionAbs.coords[0],
    missingAnims.at(i).outgoingBodyDirectionAbs.coords[1],
    missingAnims.at(i).outgoingBodyDirectionAbs.coords[2]); printf("[%i times] dir %i; velo %i;
    bodydir(rel) %i; average difference: %i\n", missingAnims.at(i).timesMissed,
    int(round(missingAnims.at(i).outgoingDirection.GetAngle2D(Vector3(0, -1, 0)) / pi * 180.0f)),
    missingAnims.at(i).outgoingVelocity,
    int(round(missingAnims.at(i).outgoingBodyDirection.GetAngle2D(Vector3(0, -1, 0)) / pi *
    180.0f)), int(round(missingAnims.at(i).angleDifference / pi * 180.0f)));
      }
      printf("*********************\n");
      missingAnims.clear();
    }
  */

  if (_positionLogging)
    positionLogFile.close();

  sig_OnExitedMatch(this);
}

void Match::SetRandomSunParams() {
  if (Verbose())
    printf("setting random sun params\n");

  float brightness = 1.0f;

  Vector3 sunPos = Vector3(-1.2f, 0.4f, 1.0f);  // sane default
  float averageHeightMultiplier = 1.3f;
  sunPos = Vector3(clamp(random(-1.7f, 1.7f), -1.0, 1.0), clamp(random(-1.7f, 1.7f), -1.0, 1.0),
                   averageHeightMultiplier);
  sunPos.Normalize();
  if (random(0, 1) > 0.5f && sunPos.coords[1] > 0.25f)
    sunPos.coords[1] = -sunPos.coords[1];  // sun more often on (default) camera side (coming from
                                           // front == clearer lighting on players)
  sunNode->GetObject("sun")->SetPosition(sunPos * 10000.0f);

  float defaultRadius = 1000000.0f;
  float sunRadius = defaultRadius;
  boost::static_pointer_cast<Light>(sunNode->GetObject("sun"))->SetRadius(sunRadius);

  Vector3 sunColorNoon(0.9, 0.8, 1.0);
  sunColorNoon *= 1.4f;
  Vector3 sunColorDusk(1.4, 0.9, 0.7);
  sunColorDusk *= 1.2f;

  float noonBias = pow(NormalizedClamp(sunPos.coords[2], 0.5f, 1.0f), 1.2f);
  Vector3 sunColor = sunColorNoon * noonBias + sunColorDusk * (1.0f - noonBias);

  Vector3 randomAddition(random(-0.1, 0.1), random(-0.1, 0.1), random(-0.1, 0.1));
  randomAddition *= 1.2f;
  sunColor += randomAddition;

  if (Verbose())
    printf("sunlight noonbias: %f, random addition: ", noonBias);
  if (Verbose())
    randomAddition.Print();

  boost::static_pointer_cast<Light>(sunNode->GetObject("sun"))->SetColor(sunColor * brightness);
}

void Match::RandomizeAdboards(boost::intrusive_ptr<Node> stadiumNode) {
  if (Verbose())
    printf("randomizing adboards..\n");

  // collect texture files

  DirectoryParser parser;
  std::vector<std::string> files;
  parser.Parse("media/textures/adboards/memes", "png", files, false);

  std::vector<boost::intrusive_ptr<Resource<Surface>>> adboardSurfaces;
  for (unsigned int i = 0; i < files.size(); i++) {
    Log(e_Notice, "Match", "RandomizeAdboards", "loading adboard file " + files.at(i));
    adboardSurfaces.push_back(ResourceManagerPool::GetInstance()
                                  .GetManager<Surface>(e_ResourceType_Surface)
                                  ->Fetch(files.at(i)));
  }
  if (Verbose())
    printf("%zu adboards loaded (out of %zu files)\n", adboardSurfaces.size(), files.size());
  if (adboardSurfaces.empty())
    return;

  // Deal a shuffled rotation so every design is used before one repeats.
  std::mt19937 adboardRandom(std::random_device{}());
  std::shuffle(adboardSurfaces.begin(), adboardSurfaces.end(), adboardRandom);
  size_t nextAdboard = 0;

  // collect adboard geoms

  std::list<boost::intrusive_ptr<Geometry>> stadiumGeoms;
  stadiumNode->GetObjects<Geometry>(e_ObjectType_Geometry, stadiumGeoms, true);
  if (Verbose())
    printf("number of stadium objects: %zu\n", stadiumGeoms.size());

  // replace

  std::list<boost::intrusive_ptr<Geometry>>::const_iterator stadiumGeomsIter = stadiumGeoms.begin();
  while (stadiumGeomsIter != stadiumGeoms.end()) {
    boost::intrusive_ptr<Geometry> geomObject = *stadiumGeomsIter;
    assert(geomObject != boost::intrusive_ptr<Object>());
    boost::intrusive_ptr<Resource<GeometryData>> adboardGeom = geomObject->GetGeometryData();

    adboardGeom->resourceMutex.lock();

    std::vector<MaterializedTriangleMesh>& tmesh =
        adboardGeom->GetResource()->GetTriangleMeshesRef();

    for (unsigned int i = 0; i < tmesh.size(); i++) {
      if (tmesh.at(i).material.diffuseTexture != boost::intrusive_ptr<Resource<Surface>>()) {
        std::string identString = tmesh.at(i).material.diffuseTexture->GetIdentString();
        // printf("%s\n", identString.c_str());
        if (identString.find("ad_placeholder") == 0) {
          tmesh.at(i).material.diffuseTexture =
              adboardSurfaces.at(nextAdboard++ % adboardSurfaces.size());
          tmesh.at(i).material.specular_amount = 0.2f;
          tmesh.at(i).material.shininess = 0.1f;
        }
      } else if (Verbose())
        printf("no diffuse texture\n");
    }

    adboardGeom->resourceMutex.unlock();

    geomObject->OnUpdateGeometryData();

    stadiumGeomsIter++;
  }
}

void Match::UpdateControllerSetup() {
  // remove current gamers
  teams[0]->DeleteHumanGamers();
  teams[1]->DeleteHumanGamers();

  // add new
  const std::vector<SideSelection> sides = menuTask->GetControllerSetup();
  for (unsigned int i = 0; i < sides.size(); i++) {
    const int controllerID = sides.at(i).controllerID;
    if ((sides.at(i).side == -1 || sides.at(i).side == 1) && controllerID >= 0 &&
        controllerID < static_cast<int>(controllers.size())) {
      int teamID = int(round(sides.at(i).side * 0.5 + 0.5));
      teams[teamID]->AddHumanGamer(controllers.at(controllerID),
                                   (e_PlayerColor)i);  // todo: proper color
      // printf("team id %i, %i\n", teamID, sides.at(i).controllerID);
    }
  }
}

void Match::SetHUDVisible(bool visible) {
  if (radar)
    visible ? radar->Show() : radar->Hide();
  if (playerHUD)
    visible ? playerHUD->Show() : playerHUD->Hide();
  // A message up when an overlay opens would otherwise stay behind it: it
  // only expires while the match runs.
  if (!visible && messageCaption)
    messageCaption->Hide();
}

void Match::RumblePlayingPads(float lowFrequency, float highFrequency, unsigned int duration_ms) {
  for (int t = 0; t < 2; t++) {
    for (HumanGamer* gamer : teams[t]->GetHumanGamers()) {
      IHIDevice* device = gamer ? gamer->GetHIDevice() : nullptr;
      if (device && device->GetDeviceType() == e_HIDeviceType_Gamepad)
        device->SetRumble(lowFrequency, highFrequency, duration_ms);
    }
  }
}

void Match::SpamMessage(const std::string& msg, int time_ms) {
  std::lock_guard<std::mutex> lock(hudRequestMutex);
  pendingMessage = msg;
  pendingMessageTime_ms = time_ms;
  hasPendingMessage = true;
}

Player* Match::GetPlayer(int playerID) {
  for (int t = 0; t < 2; t++) {
    for (unsigned int p = 0; p < teams[t]->GetAllPlayers().size(); p++) {
      if (teams[t]->GetAllPlayers().at(p)->GetID() == playerID) {
        return teams[t]->GetAllPlayers().at(p).get();
      }
    }
  }

  assert(1 == 2);  // shouldn't be here ;)
  return 0;
}

void Match::GetAllTeamPlayers(int teamID, std::vector<Player*>& players) {
  teams[teamID]->GetAllPlayers(players);
}

void Match::GetActiveTeamPlayers(int teamID, std::vector<Player*>& players) {
  teams[teamID]->GetActivePlayers(players);
}

void Match::GetOfficialPlayers(std::vector<PlayerBase*>& players) {
  officials->GetPlayers(players);
}

const MentalImage* Match::GetMentalImage(int history_ms) {
  int index = int(round((float)history_ms / 10.0));
  if (index >= (signed int)mentalImages.size())
    index = mentalImages.size() - 1;
  if (index < 0)
    index = 0;

  mentalImages.at(index)->SetTimeStampNeg_ms(index * 10.0f);

  return mentalImages.at(index).get();
}

void Match::UpdateLatestMentalImageBallPredictions() {
  if (mentalImages.size() > 0)
    mentalImages.at(0)->UpdateBallPredictions();
}

void Match::ResetSituation(const Vector3& focusPos) {
  camPos.clear();
  SetBallRetainer(nullptr);
  SetGoalScored(false);
  mentalImages.clear();
  goalScored = false;
  ballIsInGoal = false;
  for (unsigned int i = 0; i < e_TouchType_SIZE; i++) {
    lastTouchTeamIDs[i] = -1;
  }
  lastTouchTeamID = -1;
  lastGoalScorer = 0;
  bestPossessionTeamID = -1;

  mentalImages.clear();
  possessionSideHistory->Clear();

  lastBodyBallCollisionTime_ms = 0;

  ball->ResetSituation(focusPos);
  teams[0]->ResetSituation(focusPos);
  teams[1]->ResetSituation(focusPos);

  // reset temporalsmoother vars
  // todo: not sure if we may access buf_ vars here
  /*
    buf_cameraOrientation.Clear();
    buf_cameraNodeOrientation.Clear();
    buf_cameraNodePosition.Clear();
    buf_cameraFOV.Clear();
  */
}

int Match::PeriodEndMinute() const {
  switch (matchPhase) {
    case e_MatchPhase_PreMatch:
    case e_MatchPhase_1stHalf:
      return 45;
    case e_MatchPhase_1stExtraTime:
      return 105;
    case e_MatchPhase_2ndExtraTime:
    case e_MatchPhase_Penalties:
      return 120;
    default:
      return 90;
  }
}

int Match::TotalCards() const {
  int cards = 0;
  for (int t = 0; t < 2; t++) {
    if (!teams[t])
      continue;
    for (const auto& player : teams[t]->GetAllPlayers())
      cards += player->GetCards();
  }
  return cards;
}

unsigned long Match::GetPeriodEndTime_ms() const {
  return static_cast<unsigned long>(PeriodEndMinute() + std::max(0, addedMinutes.load())) * 60000UL;
}

void Match::SetMatchPhase(e_MatchPhase newMatchPhase) {
  matchPhase = newMatchPhase;
  periodGoals = 0;
  periodStartCards = TotalCards();
  addedMinutes = -1;
  if (matchPhase == e_MatchPhase_1stHalf)
    matchTime_ms = 0;
  else if (matchPhase == e_MatchPhase_2ndHalf)
    matchTime_ms = 2700000;
  else if (matchPhase == e_MatchPhase_1stExtraTime)
    matchTime_ms = 5400000;
  else if (matchPhase == e_MatchPhase_2ndExtraTime)
    matchTime_ms = 6300000;
  else if (matchPhase == e_MatchPhase_Penalties)
    matchTime_ms = 7200000;

  matchTimeExact_ms = static_cast<double>(matchTime_ms);

  if (matchPhase == e_MatchPhase_2ndHalf || matchPhase == e_MatchPhase_1stExtraTime) {
    teams[0]->RelaxFatigue(0.05f);
    teams[1]->RelaxFatigue(0.05f);
  }
}

signed int Match::GetBestPossessionTeamID() {
  return bestPossessionTeamID;
}

void Match::GameOver() {
  gameOver = true;
}

void Match::AddExcitementBoost(float amount, int duration_ms) {
  if (amount <= 0.0f || duration_ms <= 0)
    return;
  amount = clamp(amount, 0.0f, 1.0f);
  if (amount > excitementEventBoost)
    excitementEventBoost = amount;
  if (duration_ms > excitementEventTimer_ms)
    excitementEventTimer_ms = duration_ms;
}

void Match::UpdateCrowdAudio() {
  if (!pause) {
    float currentExcitement = 0.15f;
    if (IsGoalScored()) {
      currentExcitement = 1.0f;
    } else if (IsInPlay() && GetBestPossessionTeamID() != -1) {
      Team* possessionTeam = teams[GetBestPossessionTeamID()].get();
      Player* possessionPlayer = GetPlayer(possessionTeam->GetBestPossessionPlayerID());
      if (possessionPlayer) {
        float distance = (Vector3(pitchHalfW * -possessionTeam->GetSide(), 0, 0) -
                          possessionPlayer->GetPosition())
                             .GetLength();
        distance = clamp(distance / 80.0f, 0.3f, 0.7f);
        currentExcitement = pow(1.0f - distance, 1.2f);
      }
    }

    if (currentExcitement > excitement) {
      excitement = clamp(excitement * 0.97f + currentExcitement * 0.03f, 0.0f, 1.0f);
    } else {
      excitement = clamp(excitement * 0.997f + currentExcitement * 0.003f, 0.0f, 1.0f);
    }

    if (excitementEventTimer_ms > 0) {
      excitementEventTimer_ms = std::max(0, excitementEventTimer_ms - 10);
      excitementEventBoost *= excitementEventDecayRate;
      if (excitementEventTimer_ms == 0)
        excitementEventBoost = 0.0f;
    }
  }

  const float effectiveExcitement = clamp(excitement + excitementEventBoost, 0.0f, 1.0f);
  const float masterVolume = clamp(GetConfiguration()->GetReal("audio_volume", 0.5f), 0.0f, 1.0f);
  const bool crowdMuted = masterVolume == 0.0f;
  const float pauseFactor = pause ? 0.22f : 1.0f;
  const float targetGain01 = (0.18f + effectiveExcitement * 0.42f) * masterVolume * pauseFactor;
  const float targetGain02 =
      clamp((effectiveExcitement - 0.22f) / 0.78f, 0.0f, 1.0f) * 0.62f * masterVolume * pauseFactor;

  if (crowdMuted) {
    crowdAmbientGain = 0.0f;
    crowdReactionGain = 0.0f;
  } else {
    const float ambientSmoothing = targetGain01 > crowdAmbientGain ? 0.12f : 0.025f;
    const float reactionSmoothing = targetGain02 > crowdReactionGain ? 0.16f : 0.035f;
    crowdAmbientGain += (targetGain01 - crowdAmbientGain) * ambientSmoothing;
    crowdReactionGain += (targetGain02 - crowdReactionGain) * reactionSmoothing;
  }

  if ((crowdMuted && crowd01->GetGain() != 0.0f) ||
      fabs(crowd01->GetGain() - crowdAmbientGain) >= crowdGainUpdateThreshold)
    crowd01->SetGain(crowdAmbientGain);
  if ((crowdMuted && crowd02->GetGain() != 0.0f) ||
      fabs(crowd02->GetGain() - crowdReactionGain) >= crowdGainUpdateThreshold)
    crowd02->SetGain(crowdReactionGain);
}

void Match::ToggleStatsOverlay() {
  std::lock_guard<std::mutex> lock(hudRequestMutex);
  pendingStatsToggle = !pendingStatsToggle;
}

void Match::GetCameraParams(float& zoom, float& height, float& fov, float& angleFactor) {
  zoom = cameraUserZoom;
  height = cameraUserHeight;
  fov = cameraUserFOV;
  angleFactor = cameraUserAngleFactor;
}

void Match::SetCameraParams(float zoom, float height, float fov, float angleFactor) {
  cameraUserZoom = zoom;
  cameraUserHeight = height;
  cameraUserFOV = fov;
  cameraUserAngleFactor = angleFactor;
}

void Match::RefreshPlayerHUDIndicatorScale() {
  if (playerHUD)
    playerHUD->ReloadIndicatorScale();
}

void Match::RefreshMinimapSettings() {
  if (radar)
    radar->ApplySettings(ResolveMinimapPosition(), ResolveMinimapSizePercent(),
                         ResolveMinimapOrientation(), ResolveMinimapHighlightMode());
}

void Match::RefreshHumanPlayerOpacity() {
  humanPlayerOpacityPercent = SanitizeHumanPlayerOpacity(
      GetConfiguration()->GetInt(kHumanPlayerOpacityKey, _default_HumanPlayerOpacity));
}

void Match::RefreshPlayerCameraTurnSettings() {
  playerCamTurnDelay_ms = SanitizePlayerCamTurnDelay(
      GetConfiguration()->GetInt(kPlayerCamTurnDelayKey, _default_PlayerCameraTurnDelay));
  playerCamShortTurnImmediate = SanitizePlayerCamShortTurnReaction(GetConfiguration()->GetInt(
      kPlayerCamShortTurnReactionKey, _default_PlayerCameraShortTurnReaction)) != 0;
}

void Match::UpdateHumanPlayerOpacity() {
  // Resolve the followed player fresh every frame (never cache the pointer).
  Player* target =
      (cameraPerspective == e_CameraPerspective_Player) ? GetPlayerCameraTarget() : nullptr;
  float targetAlpha =
      ResolveHumanPlayerOpacityAlpha(cameraPerspective, target != nullptr, humanPlayerOpacityPercent);

  // Apply the fade to the followed player and explicitly restore everyone else to
  // full opacity. Iterating (rather than only touching the followed player) is
  // what guarantees a previously-followed player is never left transparent after
  // a switch, and that CPU players / other human players stay fully opaque. The
  // cost is one float write per player per frame.
  for (int t = 0; t < 2; t++) {
    Team* team = GetTeam(t);
    if (!team) continue;
    for (const std::unique_ptr<Player>& player : team->GetAllPlayers()) {
      if (!player) continue;
      Humanoid* humanoid = player->CastHumanoid();
      if (!humanoid) continue;
      humanoid->SetBodyOpacity(player.get() == target ? targetAlpha : 1.0f);
    }
  }
}

void Match::RefreshPlayerIndicatorScale() {
  for (int t = 0; t < 2; t++) {
    Team* team = GetTeam(t);
    if (!team)
      continue;
    for (const std::unique_ptr<Player>& player : team->GetAllPlayers()) {
      if (player)
        player->ApplyIndicatorFontSize();
    }
  }
}

Vector3 Match::CameraRelativeDirection(const Vector3& deviceDir) const {
  // Broadcast is aligned so that world axes already match screen directions; return
  // the input unchanged to keep its controls byte-for-byte identical.
  if (cameraPerspective == e_CameraPerspective_Broadcast)
    return deviceDir;
  return blunted::CameraRelativeDirection(deviceDir, cameraNodeOrientation);
}

Player* Match::GetPlayerCameraTarget() {
  // Resolve the locally controlled player fresh every frame; never cache the
  // pointer across frames (the selection can change or the player can be
  // substituted out at any time).
  Team* team = teams[0].get();
  if (!team)
    return 0;
  const std::vector<HumanGamer*>& gamers = team->GetHumanGamers();
  if (gamers.empty())
    return 0;
  int playerID = gamers[0]->GetSelectedPlayerID();
  if (playerID < 0)
    return 0;
  Player* player = team->GetPlayer(playerID);
  if (!player || !player->IsActive())
    return 0;
  return player;
}

Vector3 Match::GetPlayerCameraRightStick() const {
  // Right-stick camera override is a Player-perspective feature driven by the
  // same locally controlled gamer (human gamer 0 of teams[0]) the camera
  // follows. Devices without a right stick (keyboard) return a zero vector.
  Team* team = teams[0].get();
  if (!team)
    return Vector3(0);
  const std::vector<HumanGamer*>& gamers = team->GetHumanGamers();
  if (gamers.empty() || !gamers[0])
    return Vector3(0);
  IHIDevice* device = gamers[0]->GetHIDevice();
  if (!device)
    return Vector3(0);
  return device->GetRightStick();
}

void Match::NotifyManualPlayerSwitch() {
  cameraYawSerial++;
  // Handled on the next UpdateIngameCamera: restart the transition from the
  // current interpolated pose so the switch feels responsive but not snappy.
  playerCamPendingManualSwitch = true;
  playerCamPendingAutoSwitch = false;
}

void Match::NotifyAutoPlayerSwitch() {
  cameraYawSerial++;
  // Only update the destination: if a transition is already running we must not
  // restart it, otherwise rapid possession changes would keep the camera in a
  // perpetual blend.
  playerCamPendingAutoSwitch = true;
  playerCamPendingManualSwitch = false;
}

void Match::ResetPlayerCamera() {
  playerCamInitialized = false;
  playerCamBlending = false;
  playerCamPendingManualSwitch = false;
  playerCamPendingAutoSwitch = false;
  playerCamYaw = 0.0f;
  playerCamPitch = 0.0f;
  playerCamPosition = Vector3(0, 0, 0);
  playerCamCarrierFacing.Reset(0.0f);
  playerCamCarrierLatch.Reset();
  playerCamHaveBallYaw = false;
  playerCamBallYaw = 0.0f;
  playerCamStickOverride.Reset();
  playerCamLastUpdate_ms = GetActualTime_ms();
  playerCamPrevPerspective = cameraPerspective;
}

void Match::UpdateIngameCamera() {
  // Keep the followed human-controlled player's body opacity in sync (a no-op
  // outside the Player perspective and when the setting is 100%). Runs before the
  // per-perspective branches so the fade state is correct in every mode.
  UpdateHumanPlayerOpacity();

  // camera

  float fov;
  float zoom;
  float height;

  fov = 0.5f + cameraUserFOV * 0.5f;
  zoom = cameraUserZoom;
  height = cameraUserHeight * 1.5f;

  float playerBias = 0.6f;  // 0.7f;
  Vector3 ballPos = ball->Predict(0) * (1.0f - playerBias) +
                    GetDesignatedPossessionPlayer()->GetPosition() * playerBias;
  // look in possession player's direction
  ballPos += GetDesignatedPossessionPlayer()->GetDirectionVec() * 1.0f;
  // look in possession team's attacking direction
  ballPos += Vector3(((teams[0]->GetFadingTeamPossessionAmount() - 1.0f) * -teams[0]->GetSide() +
                      (teams[1]->GetFadingTeamPossessionAmount() - 1.0f) * -teams[1]->GetSide()) *
                         4.0f,
                     0, 0);

  ballPos.coords[2] *= 0.1f;

  if (cameraPerspective == e_CameraPerspective_Vertical) {
    // Vertical / end-to-end view: the on-screen horizontal axis is Y
    // (touchline-to-touchline) and the depth axis is X (goal-to-goal), so the
    // clamp bases are swapped relative to the side-on Broadcast view.
    //
    // The focus is clamped only lightly (small goal-area / corner insets) and is
    // deliberately NOT shrunk by Zoom or Height. The old clamp divided by
    // (zoom+0.01), which pulled the aim target toward midfield at high Zoom and
    // let the true ball near a goal line fall outside a narrow lens (the
    // "high Zoom loses the ball at the bottom end" bug). The Vertical camera
    // doesn't need a tight depth clamp for stability: its trailing distance and
    // position clamps (below) already bound the camera, and the look-at target
    // tracks the focus, so letting the focus reach the goal lines / touchlines
    // keeps the ball centred there.
    float maxPan = pitchHalfH * 0.95f;
    float maxDepth = pitchHalfW * 0.95f;
    if (fabs(ballPos.coords[1]) > maxPan)
      ballPos.coords[1] = maxPan * signSide(ballPos.coords[1]);
    if (fabs(ballPos.coords[0]) > maxDepth)
      ballPos.coords[0] = maxDepth * signSide(ballPos.coords[0]);
  } else {
    float maxW = pitchHalfW * 0.84f * (1.0 / (zoom + 0.01f));  // * (height * 0.75f + 0.25f);
    float maxH = pitchHalfH * 0.60f * (1.0 / (zoom + 0.01f)) * (height * 0.75f + 0.25f);  // 0.52f
    if (fabs(ballPos.coords[0]) > maxW)
      ballPos.coords[0] = maxW * signSide(ballPos.coords[0]);
    if (fabs(ballPos.coords[1]) > maxH)
      ballPos.coords[1] = maxH * signSide(ballPos.coords[1]);
  }

  Vector3 shudder = Vector3(random(-0.1f, 0.1f), random(-0.1f, 0.1f), 0) *
                    (ball->GetMovement().GetLength() * 0.8f + 6.0f);
  shudder *= 0.2f;
  camPos.push_back(ballPos + shudder * ((float)camPos.size() / (float)camPosSize));
  if (camPos.size() > camPosSize)
    camPos.pop_front();

  Vector3 average;
  std::deque<Vector3>::iterator camIter = camPos.begin();
  float count = 0;
  float indexSize = camPos.size();
  int index = 0;
  while (camIter != camPos.end()) {
    float weight = sin((index / indexSize - 0.3f) * 1.4f * pi) * 0.5f +
                   0.5f;  // healthy mix of latest & middle | wa: sin((x / 100 - 0.3) * 1.4 * pi) *
                          // 0.5 + 0.5 | from x = 0 to 100
    weight *= pow(
        1.0f - index / indexSize,
        0.3f);  // sharp cutoff @ latest (because cameraperson can't 'foresee' the current moment
                // that fast) | wa: (1.0 - x / 100) ^ 0.3 * (<prev formula>) | from x = 0 to 100
    average += (*camIter) * weight;
    count += weight;
    camIter++;
    index++;
  }

  average /= count;

  radian angleFac =
      1.0f - cameraUserAngleFactor * 0.4f;  // 0.0 == 90 degrees max, 1.0 == sideline view

  // normal cam

  int camMethod = 1;  // 1 == wide, 2 == birds-eye, 3 == tele

  if (!IsGoalScored() || (IsGoalScored() && goalScoredTimer < 1000)) {
    if (cameraPerspective == e_CameraPerspective_Vertical) {
      // vertical / end-to-end cam

      // Fixed yaw looking along +X from behind the -X goal: the far goal (+X) is
      // at the top of the screen and the near goal (-X) at the bottom. The
      // orientation never rotates (no halftime flip, no pan-induced yaw), so the
      // camera-relative controls stay constant. Only the elevation (pitch) is
      // aimed at the play, which tilts the view without rotating it.
      // Framing constants are initial estimates to be tuned visually.
      //
      // Zoom is inverted into a camera DISTANCE so the slider reads intuitively:
      // slider towards "close" (high) -> smaller `verticalBack` -> camera nearer
      // the goal line; slider towards "far" (low) -> larger `verticalBack` ->
      // more of the pitch. The broadcast zoom semantics are untouched.
      float verticalBack = 34.0f - cameraUserZoom * 22.0f;      // distance behind the goal line
      // Camera elevation. The minimum is set just above grass level (z ~ 1) so the
      // user can experiment with very low, near-surface camera positions; the
      // maximum (80) is unchanged from the previous range (30..80). The mapping is
      // linear, continuous and monotonic in the Height slider, and Height still
      // controls ONLY elevation — camera distance (Zoom/Aim), FOV, and the aim
      // target are all independent of it.
      float verticalHeight = 1.0f + cameraUserHeight * 79.0f;   // camera elevation (1..80)

      cameraNodeOrientation.SetAngleAxis(-0.5f * pi, Vector3(0, 0, 1));

      // Longitudinal tracking: `cameraUserAngleFactor` (labelled "Aim" in
      // Vertical) blends the camera between its FIXED behind-goal spot (Aim 0)
      // and a position that trails the ball's depth (higher Aim). The trailing
      // distance is position-dependent and now ASYMMETRIC: the bottom half keeps
      // exactly its previous weighting (reserved near the bottom goal, tightening
      // towards midfield), while the entire top half holds the midfield weighting
      // instead of becoming reserved again:
      //   longitude t   = (focusX + pitchHalfW) / (2*pitchHalfW)  (0=bottom, 1=top)
      //   halfLongitude = min(t, 0.5)     <-- clamp at midfield
      //   centre        = 1 - |2*halfLongitude - 1|   (= 2*t for t<=0.5, else 1)
      //   centreWeight  = smoothstep(centre)          (1 from midfield through the top)
      //   baseTrail     = lerp(48, 32, Zoom)  (Zoom tightens the baseline)
      //   closeTrail    = baseTrail * (1 - 0.5*centreWeight)
      //   cameraX       = lerp(cameraBackX, focusX - closeTrail, Aim)   (then clamped)
      // For t <= 0.5 this is byte-for-byte the old symmetric response (centre =
      // 2*t), so the bottom goal, bottom third and midfield framing are unchanged.
      // For t > 0.5 the old curve folded back down (centreWeight -> 0 at the top
      // goal, making it distant); clamping halfLongitude at 0.5 holds centreWeight
      // at 1, so the top third / top goal keep the same closer following distance
      // as midfield. The clamp is continuous (centreWeight is already 1 and flat at
      // t = 0.5), so there is no discontinuity or visible seam at midfield.
      //
      // Aim 0 is the unchanged least-tracking baseline: the camera sits fixed at
      // cameraBackX and only the look-at target follows the ball. This is a pure
      // translation along world X — the rig yaw (below) stays fixed, so it never
      // rotates the view or the camera-relative controls. It is driven by the
      // smoothed `average` (already ball-biased above), so the motion inherits the
      // existing camera smoothing and never follows ball height. The cameraBackX
      // floor keeps the camera behind the near goal line and maxCameraX stops it
      // drifting past midfield.
      //
      // Top-penalty-area refinement: on top of the asymmetric response above, a
      // small additional Aim-driven tightening fades in as the ball approaches the
      // top penalty area, so the camera is slightly closer to the action around
      // the top goal:
      //   topPenaltyT = (t - 0.80) / (0.92 - 0.80)   (0 at ~the 18-yard edge,
      //                                                1 just inside the area / penalty spot)
      //   topPenalty  = smoothstep(topPenaltyT)      (0 before the area, 1 deep in it)
      //   closeTrail *= 1 - Aim * 0.15 * topPenalty  (tighter trail)
      //   maxCameraX += Aim * 0.05 * pitchHalfW * topPenalty  (forward cap relaxes to match)
      // Both the trail and the forward cap relax together, because the existing
      // maxCameraX cap otherwise absorbs the tighter trail (the camera was already
      // pinned to it near the top goal). It scales with Aim, so Aim 0 is untouched
      // (still the fixed camera) and the effect is small at low Aim and modest
      // (~10% closer) at high Aim. It is localized: centreWeight is already 1
      // through the top half, and topPenalty is 0 before longitude 0.80, so
      // midfield and most of the top third are unchanged. The 0.15/0.10 factors
      // and the 0.80/0.92 ramp bounds are the tuning constants.
      float cameraBackX = -(pitchHalfW + verticalBack);
      float longitude =
          std::clamp((average.coords[0] + pitchHalfW) / (2.0f * pitchHalfW), 0.0f, 1.0f);
      float halfLongitude = std::min(longitude, 0.5f);
      float centre = 1.0f - std::fabs(2.0f * halfLongitude - 1.0f);
      float centreWeight = centre * centre * (3.0f - 2.0f * centre);
      float baseTrail = 48.0f - 16.0f * cameraUserZoom;
      float closeTrail = baseTrail * (1.0f - 0.5f * centreWeight);
      float topPenaltyT = std::clamp((longitude - 0.80f) / (0.92f - 0.80f), 0.0f, 1.0f);
      float topPenalty = topPenaltyT * topPenaltyT * (3.0f - 2.0f * topPenaltyT);
      closeTrail *= 1.0f - cameraUserAngleFactor * 0.15f * topPenalty;
      float maxCameraX = pitchHalfW * 0.45f +
                         cameraUserAngleFactor * 0.05f * pitchHalfW * topPenalty;
      float trailX = average.coords[0] - closeTrail;
      float cameraX = cameraBackX * (1.0f - cameraUserAngleFactor) +
                      trailX * cameraUserAngleFactor;
      cameraX = std::clamp(cameraX, cameraBackX, maxCameraX);

      // Sit behind the -X goal (advancing with tracking) and pan gently along the
      // touchline; translation alone does not rotate the view (the lateral aim
      // below handles turning toward the ball).
      float cameraPanY = average.coords[1] * 0.5f;
      cameraNodePosition = Vector3(cameraX, cameraPanY, verticalHeight);

      // Aim the camera at a ball-biased target so it frames the action instead of
      // a fixed midfield point. The previous elevation aim was fed a depth-clamped
      // focus (maxDepth = pitchHalfW*0.70/(zoom...)), which capped how far toward
      // either goal it could look and made Zoom/FOV magnify midfield during goal
      // kicks and corners; the depth target below now reaches the goal lines.
      //
      // The target follows the action along BOTH pitch axes while retaining space
      // around the ball:
      //   depth  (world X): reach near the goal lines (fixed inset, no zoom
      //                     division) so goal kicks / corners frame the action.
      //   lateral(world Y): interpolate from the camera's own touchline-pan
      //                     position (Angle 0 -> no lateral turn, the previous
      //                     fixed straight-ahead direction) toward the ball
      //                     (max Angle -> look almost at the ball, leaving a
      //                     little space beyond it). The response is a smooth,
      //                     symmetric, continuous function of the lateral offset,
      //                     so it is ~0 near the middle of the width and never
      //                     overreacts to small lateral moves.
      // Both target components come from the smoothed `average`, so aiming
      // inherits the existing camera smoothing.
      Vector3 aimTarget;
      aimTarget.coords[0] = std::clamp(average.coords[0], -pitchHalfW * 0.95f, pitchHalfW * 0.95f);
      aimTarget.coords[1] = cameraPanY + cameraUserAngleFactor *
                                          (average.coords[1] * 0.9f - cameraPanY);
      aimTarget.coords[2] = average.coords[2];

      // Decompose the camera->target direction into the rig's two LOCAL axes.
      // World orientation is `cameraNodeOrientation * cameraOrientation`. With the
      // fixed node yaw (-pi/2 about +Z) the camera's default local -Z view points
      // straight down, and (verified numerically against the real Quaternion) the
      // camera-local yaw-then-pitch composition
      //   cameraOrientation = yaw(lateralAim,+Z) * pitch(elevation,+X)
      // aims that default view at the target when
      //   lateralAim = atan2(dy, dx)   (world heading of the target: 0 = straight
      //                                down the pitch, +ve toward the +Y touchline,
      //                                -ve toward the -Y touchline -- symmetric)
      //   elevation  = atan2(groundDist, verticalDrop)  (angle from vertical)
      // The camera pivots at its own position, so turning changes neither its
      // distance nor its elevation. The rig yaw is untouched, so the fixed pitch
      // orientation, the no-halftime-flip rule and the camera-relative controls
      // (which read only cameraNodeOrientation) are all preserved.
      float dx = aimTarget.coords[0] - cameraNodePosition.coords[0];
      float dy = aimTarget.coords[1] - cameraNodePosition.coords[1];
      float groundDist = sqrt(dx * dx + dy * dy);
      if (groundDist < 1.0f)
        groundDist = 1.0f;
      float verticalDrop = cameraNodePosition.coords[2] - aimTarget.coords[2];
      if (verticalDrop < 1.0f)
        verticalDrop = 1.0f;
      float elevation = atan2(groundDist, verticalDrop);
      float lateralAim = atan2(dy, dx);
      lateralAim = std::clamp(lateralAim, -(radian)(60.0f * pi / 180.0f),
                              (radian)(60.0f * pi / 180.0f));

      Quaternion elevationRot;
      elevationRot.SetAngleAxis(elevation, Vector3(1, 0, 0));
      Quaternion lateralRot;
      lateralRot.SetAngleAxis(lateralAim, Vector3(0, 0, 1));
      cameraOrientation = lateralRot * elevationRot;

      // Experimental FOV range for Vertical (12°..92°). Lowered from the previous
      // 20°..100° because the old minimum (20°) was still not close enough for
      // the user's preferred framing; 12° gives a meaningfully closer (≈1.7× the
      // magnification of 20°) closest view while 92° still allows useful wide
      // framing. Higher slider = wider lens = more of the pitch but smaller
      // players; lower = narrower = magnified. Monotonic. The broadcast FOV
      // mapping is unchanged.
      cameraFOV = 12.0f + cameraUserFOV * 80.0f;
      cameraNearCap = 1.0f;
      cameraFarCap = 280;

    } else if (cameraPerspective == e_CameraPerspective_Player) {
      // Player / third-person follow cam. The camera FACING is chosen by one of
      // two modes and the rendered yaw eases toward that target (never snaps):
      //
      //   Ball-tracking (controlled player does NOT have the ball): face toward
      //   the ball, continuously, with no stability delay, so the ball and the
      //   surrounding play stay framed even while the player is stationary.
      //
      //   Ball-carrier (controlled player HAS the ball): follow the player's
      //   BODY facing (GetBodyDirectionVec) behind a one-second stability
      //   countdown so the camera holds still while they turn to read the pitch.
      //
      // Camera POSITION is always derived from the RENDERED yaw (never the
      // target), so it stays spatially coherent while the view rotates.
      //
      // Leaving Player mode discards all of this state (playerCamPrevPerspective
      // is reset by SetCameraPerspective), so re-entering is a fresh activation.
      Player* target = GetPlayerCameraTarget();
      if (playerCamPrevPerspective != e_CameraPerspective_Player) {
        // Perspective changed (Broadcast/Vertical -> Player): fresh activation,
        // discard any stale transition/yaw state.
        ResetPlayerCamera();
      }
      playerCamPrevPerspective = e_CameraPerspective_Player;

      // No valid selected player: freeze the complete last valid camera pose
      // (position, yaw, pitch, projection). Do not fall back to the ball or
      // another player, and do not touch the camera outputs at all.
      if (!target) {
        cameraYawSerial++;  // basis invalidated; held input rebases when they return
        return;
      }

      unsigned long now_ms = GetActualTime_ms();
      float dt = (now_ms - playerCamLastUpdate_ms) / 1000.0f;
      playerCamLastUpdate_ms = now_ms;
      dt = std::clamp(dt, 0.0f, 0.1f);  // a long stall must not explode the smoothing

      Vector3 focus = target->GetPosition();
      float distance = blunted::PlayerCameraDistance(cameraUserZoom);
      float elevation = blunted::PlayerCameraElevation(cameraUserHeight);
      cameraFOV = blunted::PlayerCameraFOV(cameraUserFOV);

      // Body orientation (GetBodyDirectionVec) is the authoritative facing for
      // the ball-carrier mode and for look-ahead. Movement never influences it.
      Vector3 facing = target->GetBodyDirectionVec();
      facing.coords[2] = 0;
      float facingLen = facing.GetLength();
      if (facingLen > 0.0001f)
        facing *= 1.0f / facingLen;
      else
        facing = Vector3(0, -1, 0);  // degenerate: keep a valid (previous-yaw) basis
      radian facingYaw = blunted::PlayerCameraYaw(facing);

      // Ball-relative yaw for the ball-tracking mode. A degenerate geometry
      // (ball nearly coincident with the player) retains the last valid yaw.
      Ball* ball = GetBall();
      Vector3 ballPos = ball ? ball->Predict(0) : focus;
      radian ballYaw = facingYaw;
      if (blunted::PlayerCameraBallYaw(focus, ballPos, ballYaw)) {
        playerCamBallYaw = ballYaw;
        playerCamHaveBallYaw = true;
      }
      radian effectiveBallYaw = playerCamHaveBallYaw ? playerCamBallYaw : facingYaw;

      // Possession: is the CONTROLLED player the actual ball carrier (not just
      // their team)? HasPossession() is the per-frame per-player flag refreshed
      // from AI_HasPossession and stays engaged throughout ordinary carrying and
      // dribbling. (GetBallRetainer() is NOT used here: it is only held while the
      // ball is superglued to a body part during a retain-state animation and is
      // cleared between dribble touches, which made `carrier` flicker false and
      // silently drop the camera back into ball-tracking mid-carry.)
      // CarrierLatch adds a short loss-grace that bridges momentary possession
      // dips so a stable carry is never interrupted, while a genuine loss still
      // returns the camera to ball-tracking.
      bool possession = target->HasPossession();
      bool wasCarrier = playerCamCarrierLatch.carrier;  // debounced state last frame
      bool carrier = playerCamCarrierLatch.Update(possession, now_ms);

      // A possession-mode change re-arms the carrier stabilizer so no stale
      // countdown survives into the new mode.
      if (carrier != wasCarrier) {
        playerCamCarrierFacing.Reset(carrier ? facingYaw : effectiveBallYaw);
      }

      // Advance the ball-carrier stability countdown and pick this frame's
      // camera-facing target by mode.
      if (carrier) {
        playerCamCarrierFacing.Update(facingYaw, now_ms, playerCamTurnDelay_ms,
                                      playerCamShortTurnImmediate);
      }
      radian targetYaw = carrier ? playerCamCarrierFacing.acceptedYaw : effectiveBallYaw;

      // Pitch (angle from vertical) that aims the default straight-down view at
      // the look-ahead target from a given camera pose. Yaw lives in the node,
      // so this is the Vertical cam's decomposition minus the lateral term.
      // Look-ahead is CONSTANT and always applies the configured Aim distance,
      // moving or stationary. Its DIRECTION is ball-relative when the controlled
      // player is NOT carrying the ball (so a high camera keeps the ball and the
      // play framed even while the player retreats/faces away). When they ARE
      // carrying it, look-ahead follows the carrier's STABILIZED heading -- the
      // same acceptedYaw the delayed camera-turn logic holds -- rather than the
      // instantaneous body-facing or the ball. This is what keeps the VIEWING
      // ANGLE (camera pitch) stable during a large turn: the camera position is
      // derived from that same locked heading, so the camera-to-target geometry
      // pitchForPose measures stays constant for the whole countdown instead of
      // collapsing as the ball swings to the player's new side. Aim and camera
      // then move together once the turn is accepted. The slider only scales the
      // distance, never the direction.
      float lookAheadDist = blunted::PlayerCameraLookAhead(cameraUserAngleFactor);
      blunted::PlayerCameraLook look = blunted::PlayerCameraLookAheadTarget(
          focus, ballPos, facing, carrier, playerCamCarrierFacing.acceptedYaw, facingYaw,
          lookAheadDist);
      Vector3 lookTarget = look.target;
      auto pitchForPose = [&](const Vector3& camPos) {
        Vector3 toTarget = lookTarget - camPos;
        float groundDist = std::max(toTarget.coords[0] * toTarget.coords[0] +
                                        toTarget.coords[1] * toTarget.coords[1],
                                    1.0f);
        groundDist = sqrt(groundDist);
        float verticalDrop = std::max(camPos.coords[2] - lookTarget.coords[2], 1.0f);
        return atan2(groundDist, verticalDrop);
      };

      // Behind-position for a given yaw, clamped to the pitch rim. Always built
      // from the RENDERED yaw so position never leads the view.
      auto behindPos = [&](radian yaw) {
        Vector3 yawForward(-std::sin(yaw), std::cos(yaw), 0);
        Vector3 p = focus - yawForward * distance + Vector3(0, 0, elevation);
        p.coords[0] = std::clamp(p.coords[0], -pitchFullHalfW, pitchFullHalfW);
        p.coords[1] = std::clamp(p.coords[1], -pitchFullHalfH, pitchFullHalfH);
        return p;
      };

      if (!playerCamInitialized) {
        // Very first activation: adopt the mode target directly, no blend.
        playerCamCarrierFacing.Reset(targetYaw);
        playerCamCarrierLatch.Reset();
        playerCamCarrierLatch.Update(possession, now_ms);  // prime for this player
        playerCamYaw = targetYaw;
        playerCamPosition = behindPos(playerCamYaw);
        playerCamPitch = pitchForPose(playerCamPosition);
        playerCamInitialized = true;
      } else if (playerCamPendingManualSwitch || playerCamPendingAutoSwitch) {
        // Player switch: a different player is now controlled. Re-arm mode state
        // for the NEW player (no stale countdown, no grace carried over from the
        // previous player) and start a short responsive blend from the current
        // pose. A switch must NOT be read as a normal direction change.
        playerCamCarrierFacing.Reset(targetYaw);
        playerCamCarrierLatch.Reset();
        playerCamCarrierLatch.Update(possession, now_ms);  // re-prime for new player
        if (playerCamPendingManualSwitch || !playerCamBlending) {
          playerCamBlendFromPos = playerCamPosition;
          playerCamBlendFromYaw = playerCamYaw;
          playerCamBlendFromPitch = playerCamPitch;
          playerCamBlendStart_ms = now_ms;
          playerCamBlending = true;
        }
        playerCamPendingManualSwitch = false;
        playerCamPendingAutoSwitch = false;
      }

      if (playerCamBlending) {
        // Smoothstep position + shortest-arc yaw toward the (moving) target pose.
        // Position endpoint tracks the RENDERED yaw so it stays coherent.
        float b = (now_ms - playerCamBlendStart_ms) / 1000.0f / playerCamBlendDuration;
        b = std::clamp(b, 0.0f, 1.0f);
        float s = b * b * (3.0f - 2.0f * b);
        if (b >= 1.0f)
          playerCamBlending = false;
        playerCamYaw = blunted::LerpAngle(playerCamBlendFromYaw, targetYaw, s);
        playerCamPosition = playerCamBlendFromPos * (1.0f - s) + behindPos(playerCamYaw) * s;
        playerCamPitch = blunted::LerpAngle(playerCamBlendFromPitch,
                                            pitchForPose(playerCamPosition), s);
      } else {
        // Ordinary follow: ease the rendered yaw toward the mode target, then
        // derive position from that rendered yaw so the camera orbits the player
        // while rotating rather than jumping to a new behind-position.
        playerCamYaw = blunted::ApproachYaw(playerCamYaw, targetYaw, dt,
                                            kPlayerCamYawApproachSec);
        float followBlend = 1.0f - exp(-dt / kPlayerCamFollowSmoothSec);
        Vector3 pos = behindPos(playerCamYaw);
        playerCamPosition = playerCamPosition * (1.0f - followBlend) + pos * followBlend;
        playerCamPitch += (pitchForPose(playerCamPosition) - playerCamPitch) * followBlend;
      }

      // Temporary right-stick override, layered on top of the LIVE baseline
      // pose (the tracking/carrier/look-ahead state above is never modified by
      // it). Only the two offsets are stored, so releasing the stick decays
      // them back onto the CURRENT baseline rather than a snapshot taken when
      // the stick first moved.
      Vector3 stick = GetPlayerCameraRightStick();
      playerCamStickOverride.Update(stick.coords[0], stick.coords[1], dt);
      radian outYaw = playerCamYaw + playerCamStickOverride.yawOffset;
      float outHeight = blunted::PlayerCamStickHeight(elevation, stick.coords[1]);
      if (!playerCamStickOverride.yawOffset && outHeight == elevation) {
        // No override in effect: publish the baseline pose unchanged.
        cameraNodePosition = playerCamPosition;
        cameraNodeOrientation.SetAngleAxis(playerCamYaw, Vector3(0, 0, 1));
        cameraOrientation.SetAngleAxis(playerCamPitch, Vector3(1, 0, 0));
      } else {
        // Position follows the RENDERED yaw so the camera orbits the player
        // while rotated, and pitch is recomputed from the raised/lowered
        // position so the look-ahead target stays centred (an actual
        // camera-height change, not a zoom or a slider value).
        cameraNodePosition = behindPos(outYaw);
        cameraNodePosition.coords[2] = outHeight;
        cameraNodeOrientation.SetAngleAxis(outYaw, Vector3(0, 0, 1));
        cameraOrientation.SetAngleAxis(pitchForPose(cameraNodePosition), Vector3(1, 0, 0));
      }
      cameraNearCap = 0.3f;
      cameraFarCap = 280;

    } else if (camMethod == 1) {
      // wide cam

      zoom = (0.6f + zoom * 1.0f) * (1.0f / fov);
      height = 4.0f + height * 10;

      float distRot = average.coords[1] / 800.0f;

      cameraOrientation.SetAngleAxis(distRot + (0.42f - height * 0.01f) * pi, Vector3(1, 0, 0));
      cameraNodeOrientation.SetAngleAxis(
          (-average.coords[0] / pitchHalfW) * (1.0f - angleFac) * 0.25f * pi * 1.24f,
          Vector3(0, 0, 1));
      cameraNodePosition =
          average *
              Vector3(1.0f * (1.0f - cameraUserAngleFactor * 0.2f) * (1.0f - cameraUserZoom * 0.3f),
                      0.9f - cameraUserZoom * 0.3f, 0.2f) +
          Vector3(0, -41.4f - (cameraUserFOV * 3.7f) + pow(height, 1.2f) * 0.46f, 10.0f + height) *
              zoom;
      cameraFOV = (fov * 28.0f) - (cameraNodePosition.coords[1] / 30.0f);
      cameraNearCap = cameraNodePosition.coords[2];
      cameraFarCap = 200;

    } else if (camMethod == 2) {
      // birds-eye cam

      cameraOrientation = QUATERNION_IDENTITY;
      cameraNodeOrientation = QUATERNION_IDENTITY;
      cameraNodePosition = average * Vector3(1, 1, 0) + Vector3(0, 0, 50 + zoom * 20.0);
      cameraFOV = 28;
      cameraNearCap = 40 + height - 5;
      cameraFarCap = 250;  // 65 + height * 1.2; doesn't work wtf?

    } else if (camMethod == 3) {
      // tele cam

      zoom = (0.6f + zoom * 1.0f) * (1.0f / fov);

      cameraOrientation.SetAngleAxis(0.3f * pi * height + 0.4f * pi * (1.0 - height),
                                     Vector3(1, 0, 0));
      cameraNodeOrientation = QUATERNION_IDENTITY;
      Vector3 offset =
          Vector3(0, -175.0f, 125.0f) * height + Vector3(0, -230.0f, 65.0f) * (1.0 - height);
      cameraNodePosition = average * Vector3(0.9f, 0.7f, 0.2f) + offset * zoom * 0.4f;
      cameraFOV = 15.0f;
      cameraNearCap = 50 + zoom * 10.0f;
      cameraFarCap = 300;
    }

  } else {
    // scorer cam

    Vector3 targetPos = ball->Predict(0).Get2D();
    if (lastGoalScorer) {
      targetPos = lastGoalScorer->GetPosition();
    }

    radian rot = (float)goalScoredTimer * 0.0005f;
    cameraOrientation.SetAngleAxis(0.45f * pi, Vector3(1, 0, 0));
    cameraNodeOrientation.SetAngleAxis(rot, Vector3(0, 0, 1));
    cameraNodePosition = targetPos + Vector3(0, -1, 0).GetRotated2D(rot) * 15.0f + Vector3(0, 0, 3);
    cameraFOV = 35.0f;

    cameraNearCap = 1;
    cameraFarCap = 220;

    if (goalScoredTimer == 6000) {
      pause = true;
      sig_OnExtendedReplayMoment(this);
    }
  }
}

// THE SPICE

void Match::Get() {}

void Match::Process() {
  unsigned long time_ms =
      EnvironmentManager::GetInstance().GetTime_ms() - gameSequenceInfo.startTime_ms;
  timeSincePreviousProcess_ms = time_ms - GetPreviousProcessTime_ms();
  previousProcessTime_ms = time_ms;

  // Debug lighting shortcut. F1 is also the default keyboard Select binding,
  // so release builds must not swallow it.
  if (!IsReleaseVersion() && UserEventManager::GetInstance().GetKeyboardState(SDLK_F1)) {
    SetRandomSunParams();
    UserEventManager::GetInstance().SetKeyboardState(SDLK_F1, false);
  }

  // Tell the game page once; the full-time screen used to be re-created
  // every frame. Wait while no page listens (an overlay is up), so the end of
  // the match is never missed.
  if (gameOver && !gameOverSignalled && !sig_OnGameOver.empty()) {
    gameOverSignalled = true;
    sig_OnGameOver(this);
  }

  if (!pause) {
    if (IsInPlay()) {
      CheckBallCollisions();  // todo: should not read geoms during process
    }

    // HIJ IS EEN HONDELUUUL

    referee->Process();

    // ball

    previousBallPos = ball->Predict(0);
    ball->Process();

    // create mental images for the AI to use

    auto mentalImage = std::make_shared<MentalImage>(this);
    mentalImage->TakeSnapshot();
    mentalImages.insert(mentalImages.begin(), mentalImage);
    if (mentalImages.size() > 30) {
      mentalImages.pop_back();
    }

    // obvious

    teams[0]->UpdateSwitch();
    teams[1]->UpdateSwitch();
    teams[0]->Process();
    teams[1]->Process();
    officials->Process();

    teams[0]->UpdatePossessionStats();
    teams[1]->UpdatePossessionStats();
    CalculateBestPossessionTeamID();

    if (GetBallRetainer() == 0) {
      signed int bestTeamID = GetBestPossessionTeamID();
      if (bestTeamID != -1) {
        Player* candidate = teams[GetBestPossessionTeamID()]->GetDesignatedTeamPossessionPlayer();
        if (candidate != GetDesignatedPossessionPlayer()) {
          unsigned int designatedTime =
              GetDesignatedPossessionPlayer()->GetTimeNeededToGetToBall_ms();
          unsigned int candidateTime = candidate->GetTimeNeededToGetToBall_ms();
          float timeRating = (float)(candidateTime + 10) / (float)(designatedTime + 10);
          if (timeRating < 0.85f)
            designatedPossessionPlayer = candidate;
        }
      } else {
        // just stick with current team
        designatedPossessionPlayer = teams[GetDesignatedPossessionPlayer()->GetTeamID()]
                                         ->GetDesignatedTeamPossessionPlayer();
      }
    } else {
      designatedPossessionPlayer = GetBallRetainer();
    }

    // if (GetDebugMode() == e_DebugMode_Tactical)
    // GetLargeDebugCircle()->SetPosition(designatedPossessionPlayer->GetPosition());

    CheckHumanoidCollisions();  // todo: should not read geoms during process

    // time

    if (IsInPlay() && !IsInSetPiece()) {
      matchTimeExact_ms +=
          MatchDurationGameTimeFromRealMilliseconds(10.0, matchDurationMinutes, matchTimeScale);
      matchTime_ms = static_cast<unsigned long>(matchTimeExact_ms);

      // The fourth official's board goes up as the period reaches its end.
      const bool timedPeriod =
          matchPhase == e_MatchPhase_1stHalf || matchPhase == e_MatchPhase_2ndHalf ||
          matchPhase == e_MatchPhase_1stExtraTime || matchPhase == e_MatchPhase_2ndExtraTime;
      if (timedPeriod && addedMinutes < 0 &&
          matchTime_ms >= static_cast<unsigned long>(PeriodEndMinute()) * 60000UL) {
        const int added =
            StoppageMinutes(periodGoals, TotalCards() - periodStartCards, PeriodEndMinute());
        addedMinutes = added;
        SpamMessage(TRF("ingame_added_time", {std::to_string(added)}), 3000);
      }
    }
    actualTime_ms += 10;
    if (IsGoalScored())
      goalScoredTimer += 10;
    else
      goalScoredTimer = 0;

    if (IsInPlay() && !IsInSetPiece())
      GetMatchData()->AddPossessionTime_10ms(designatedPossessionPlayer->GetTeamID());

    // check for goals

    bool t1goal = CheckForGoal(teams[0]->GetSide());
    bool t2goal = CheckForGoal(teams[1]->GetSide());
    if (t1goal)
      ballIsInGoal = true;
    if (t2goal)
      ballIsInGoal = true;
    if (IsInPlay()) {
      if (t1goal) {
        matchData->SetGoalCount(teams[1]->GetID(), matchData->GetGoalCount(1) + 1);
        goalScored = true;
        lastGoalTeamID = teams[1]->GetID();
        teams[1]->GetController()->UpdateTactics();
      }
      if (t2goal) {
        matchData->SetGoalCount(teams[0]->GetID(), matchData->GetGoalCount(0) + 1);
        goalScored = true;
        lastGoalTeamID = teams[0]->GetID();
        teams[0]->GetController()->UpdateTactics();
      }
      if (t1goal || t2goal) {
        periodGoals++;
        AddExcitementBoost(1.0f, 5000);

        RumblePlayingPads(0.8f, 0.8f, 1000);

        // find out who scored
        bool ownGoal = true;
        if (GetLastTouchTeamID(e_TouchType_Intentional_Kicked) == GetLastGoalTeamID() ||
            GetLastTouchTeamID(e_TouchType_Intentional_Nonkicked) == GetLastGoalTeamID())
          ownGoal = false;

        if (!ownGoal) {
          lastGoalScorer = teams[GetLastGoalTeamID()]->GetLastTouchPlayer();
          std::string goalWord = Localization::GetInstance().Translate("ingame_goal");
          if (lastGoalScorer) {
            matchData->AddGoalScorer(GetLastGoalTeamID(),
                                     lastGoalScorer->GetPlayerData()->GetDatabaseID(),
                                     MatchMinuteText(GetMatchTime_ms(), PeriodEndMinute()));
            SpamMessage(goalWord + "! " + matchData->GetTeamData(GetLastGoalTeamID())->GetName() +
                            " (" + lastGoalScorer->GetPlayerData()->GetLastName() + ")",
                        4000);
          } else {
            SpamMessage(goalWord + "!", 4000);
          }
        } else {  // own goal
          lastGoalScorer = teams[abs(GetLastGoalTeamID() - 1)]->GetLastTouchPlayer();
          std::string ownGoalWord = Localization::GetInstance().Translate("ingame_owngoal");
          if (lastGoalScorer) {
            SpamMessage(ownGoalWord + "! " + lastGoalScorer->GetPlayerData()->GetLastName(), 4000);
          } else {
            SpamMessage(ownGoalWord + "!", 4000);
          }
        }
      }
    }

    // average possession side

    if (IsInPlay()) {
      if (GetBestPossessionTeamID() >= 0) {
        float sideValue = 0;
        sideValue += (GetTeam(0)->GetFadingTeamPossessionAmount() - 0.5f) * GetTeam(0)->GetSide();
        sideValue += (GetTeam(1)->GetFadingTeamPossessionAmount() - 0.5f) * GetTeam(1)->GetSide();
        possessionSideHistory->Insert(sideValue);
      }
    }

    if (GetReferee()->GetBuffer().active == true &&
        (GetReferee()->GetCurrentFoulType() == 2 || GetReferee()->GetCurrentFoulType() == 3) &&
        GetReferee()->GetBuffer().stopTime < GetActualTime_ms() - 1000) {
      if (GetReferee()->GetBuffer().prepareTime > GetActualTime_ms()) {  // FOUL, film referee
        SetAutoUpdateIngameCamera(false);
        FollowCamera(cameraOrientation, cameraNodeOrientation, cameraNodePosition, cameraFOV,
                     officials->GetReferee()->GetPosition() + Vector3(0, 0, 0.8f), 1.5f);
        cameraNearCap = 1;
        cameraFarCap = 220;
        if (officials->GetReferee()->GetCurrentFunctionType() == e_FunctionType_Special)
          referee->AlterSetPiecePrepareTime(GetActualTime_ms() + 1000);
      } else {  // back to normal
        SetAutoUpdateIngameCamera(true);
      }
    }

  }  // end if !pause

  UpdateCrowdAudio();

  if (autoUpdateIngameCamera)
    UpdateIngameCamera();

  if (!pause) {
    unsigned int zoomTime = 2000;
    unsigned int startTime = 0;
    if (actualTime_ms < zoomTime + startTime) {  // nice effect at the start

      Quaternion initialOrientation = QUATERNION_IDENTITY;
      initialOrientation.SetAngleAxis(0.0f * pi, Vector3(1, 0, 0));
      Quaternion zOrientation = QUATERNION_IDENTITY;
      initialOrientation = zOrientation * initialOrientation;

      Vector3 initialPosition = Vector3(0.0f, 0.0f, 60.0);

      int subTime = clamp(actualTime_ms - startTime, 0, zoomTime);
      float bias = subTime / (float)(zoomTime);
      bias *= pi;
      bias = sin(bias - 0.5f * pi) * -0.5f + 0.5f;

      cameraOrientation = cameraOrientation.GetSlerped(bias, QUATERNION_IDENTITY);
      cameraNodeOrientation = cameraNodeOrientation.GetSlerped(bias, initialOrientation);
      cameraNodePosition = cameraNodePosition * (1.0f - bias) + initialPosition * bias;
      cameraFOV = cameraFOV * (1.0f - bias) + 40 * bias;
      cameraNearCap = cameraNearCap * (1.0f - bias) + 2.0f * bias;
    }
  }  // end if !pause

  // tactics debug

  if (tacticsDebug && actualTime_ms % 1000 == 0) {
    for (unsigned int teamID = 0; teamID < 2; teamID++) {
      const TeamTactics& tactics = matchData->GetTeamData(teamID)->GetTactics();
      const map_Properties* userMods = tactics.userProperties.GetProperties();
      map_Properties::const_iterator tacIter = userMods->begin();
      int i = 0;
      while (tacIter != userMods->end()) {
        // printf("setting tactical debug item %s (%s)\n", (*tacIter).first.c_str(),
        // (*tacIter).second.c_str());
        float userValue = atof((*tacIter).second.c_str());
        float autoValue = 0.0f;  // autoTacticsModifiers.GetReal((*tacIter).first.c_str(), 0.5f);
        // float liveValue = liveTacticsModifiers.GetReal((*tacIter).first.c_str(), 0.5f);
        // printf("%s for team %i (entry %i): %f %f %f\n", (*tacIter).first.c_str(), teamID, i,
        // userValue, autoValue, liveValue);
        tacticsDebug->SetValue(i, 0, teamID, userValue);
        tacticsDebug->SetValue(i, 1, teamID, autoValue);
        // tacticsDebug->SetValue(i, 2, teamID, liveValue);
        tacIter++;
        i++;
      }
    }
  }

  // log

  if (!pause && _positionLogging) {
    std::string frame = "frame" + int_to_str(GetActualTime_ms() / 10) + ":\n";
    positionLogFile << frame.c_str();

    Vector3 pos = ball->Predict(0);
    std::string bla = "    ball: " + real_to_str(pos.coords[0]) + ", " +
                      real_to_str(pos.coords[1]) + ", " + real_to_str(pos.coords[2]) + "\n";
    positionLogFile << bla.c_str();

    std::vector<Player*> playas;
    int count = 1;
    for (int teamID = 0; teamID < 2; teamID++) {
      bla = "    team" + int_to_str(teamID + 1) + ":\n";
      positionLogFile << bla.c_str();
      GetActiveTeamPlayers(teamID, playas);
      for (unsigned int i = 0; i < playas.size(); i++) {
        Vector3 pos = playas.at(i)->GetPosition();
        bla = "        player" + int_to_str(count) + ": " + real_to_str(pos.coords[0]) + ", " +
              real_to_str(pos.coords[1]) + ", 0\n";
        positionLogFile << bla.c_str();
        count++;
      }
      playas.clear();
    }

    positionLogFile << bla.c_str();
  }

  iterations.Lock();
  iterations.data++;
  iterations.Unlock();
}

void Match::PreparePutBuffers() {
  gameSequenceInfo = GetScheduler()->GetTaskSequenceInfo("game");
  unsigned long time_ms =
      EnvironmentManager::GetInstance().GetTime_ms() - gameSequenceInfo.startTime_ms;
  timeSincePreviousPreparePut_ms = time_ms - GetPreviousPreparePutTime_ms();
  previousPreparePutTime_ms = time_ms;

  // snapshot time is the time that is 'represented' by the snapshot
  unsigned long snapshotTime_ms = gameSequenceInfo.timesRan * gameSequenceInfo.sequenceTime_ms;
  // printf("%lu, %lu\n", (GetIterations() - 1) * 10, gameSequenceInfo.timesRan *
  // gameSequenceInfo.sequenceTime_ms); printf("PREP time: %lu, snapshot time: %lu, actual time:
  // %lu\n", time_ms, snapshotTime_ms, actualTime_ms);

  if (!GetPause()) {
    ball->PreparePutBuffers(snapshotTime_ms);
    teams[0]->PreparePutBuffers(snapshotTime_ms);
    teams[1]->PreparePutBuffers(snapshotTime_ms);
    officials->PreparePutBuffers(snapshotTime_ms);
  }

  buf_cameraOrientation.SetValue(cameraOrientation, snapshotTime_ms);
  buf_cameraNodeOrientation.SetValue(cameraNodeOrientation, snapshotTime_ms);

  // test fun!
  // float xfun = sin((float)EnvironmentManager::GetInstance().GetTime_ms() * 0.001f) * 60;
  // float xfun = sin((float)(EnvironmentManager::GetInstance().GetTime_ms() +
  // PredictFrameTimeToGo_ms(7)) * 0.001f) * 60; float xfun = sin(snapshotTime_ms * 0.001f) * 60.0f;
  // buf_cameraNodePosition.SetValue(cameraNodePosition + Vector3(xfun, 0, 0), snapshotTime_ms);
  buf_cameraNodePosition.SetValue(cameraNodePosition, snapshotTime_ms);

  // printf("timetogo prediction: %i ms\n", PredictFrameTimeToGo_ms(7));

  buf_cameraFOV.SetValue(cameraFOV, snapshotTime_ms);
  buf_cameraNearCap = cameraNearCap;
  buf_cameraFarCap = cameraFarCap;

  buf_matchTime_ms = matchTime_ms;
  buf_actualTime_ms = actualTime_ms;
}

void Match::FetchPutBuffers() {
  if (GetIterations() < 1)
    return;  // no processes done yet

  unsigned long time_ms =
      EnvironmentManager::GetInstance().GetTime_ms() - gameSequenceInfo.startTime_ms;
  timeSincePreviousPut_ms = time_ms - GetPreviousPutTime_ms();
  previousPutTime_ms = time_ms;
  unsigned long putTime_ms =
      time_ms;  // - gameSequenceInfo.startTime_ms; // test: + PredictFrameTimeToGo_ms(7) - 15;
  // printf("FETCH time: %lu - seqstarttime: %lu = put time: %lu, times ran * 10: %i\n", time_ms,
  // gameSequenceInfo.startTime_ms, putTime_ms, (int)gameSequenceInfo.timesRan *
  // gameSequenceInfo.sequenceTime_ms); printf("FETCH buf - snapshot time delta: %i\n",
  // (int)putTime_ms - (int)gameSequenceInfo.timesRan * gameSequenceInfo.sequenceTime_ms);
  fetchedbuf_timeDelta =
      (int)putTime_ms - (int)gameSequenceInfo.timesRan * gameSequenceInfo.sequenceTime_ms;

  fetchedbuf_matchTime_ms = buf_matchTime_ms;
  fetchedbuf_actualTime_ms = buf_actualTime_ms;

  fetchedbuf_cameraOrientation = buf_cameraOrientation.GetValue(putTime_ms);
  fetchedbuf_cameraNodeOrientation = buf_cameraNodeOrientation.GetValue(putTime_ms);
  fetchedbuf_cameraNodePosition = buf_cameraNodePosition.GetValue(putTime_ms);
  fetchedbuf_cameraFOV = buf_cameraFOV.GetValue(putTime_ms);
  fetchedbuf_cameraNearCap = buf_cameraNearCap;
  fetchedbuf_cameraFarCap = buf_cameraFarCap;

  if (!GetPause()) {
    ball->FetchPutBuffers(putTime_ms);
    teams[0]->FetchPutBuffers(putTime_ms);
    teams[1]->FetchPutBuffers(putTime_ms);
    officials->FetchPutBuffers(putTime_ms);
  }
}

void Match::Put() {
  if (GetIterations() < 2)
    return;  // no processes done yet (todo: this is not the correct way to measure that :p)

  // fun!
  // sunNode->SetPosition(Vector3(sin(buf_actualTime_ms * 0.001) * 3000, cos(buf_actualTime_ms *
  // 0.001) * 3000, 1000.0));

  /*
    unsigned long time_ms = EnvironmentManager::GetInstance().GetTime_ms();
    timeSincePreviousPut_ms = time_ms - GetPreviousPutTime_ms();
    previousPutTime_ms = time_ms;
    unsigned long putTime_ms = time_ms - gameSequenceInfo.startTime_ms; // test: +
    PredictFrameTimeToGo_ms(7) - 15;
    //printf("PUT time: %lu - seqstarttime: %lu = put time: %lu, times ran * 10: %i\n", time_ms,
    gameSequenceInfo.startTime_ms, putTime_ms, (int)gameSequenceInfo.timesRan *
    gameSequenceInfo.sequenceTime_ms);
    //printf("PUT put - snapshot time delta: %i\n", (int)putTime_ms - (int)gameSequenceInfo.timesRan
    * gameSequenceInfo.sequenceTime_ms);
  */

  camera->SetPosition(Vector3(0, 0, 0), false);
  camera->SetRotation(fetchedbuf_cameraOrientation, false);
  cameraNode->SetPosition(fetchedbuf_cameraNodePosition, false);
  /*
    int targetTime = EnvironmentManager::GetInstance().GetTime_ms() - 10;
    float bias = NormalizedClamp(targetTime, buf_testTime[0], buf_testTime[1] + 1);
    //printf("%i (%i - %i)\n", targetTime, buf_testTime[0], buf_testTime[1]);

    unsigned long time_ms = EnvironmentManager::GetInstance().GetTime_ms();
    int diff = buf_testTime[1] - buf_testTime[0];
    printf("%i to %i (%i)\n", buf_testTime[0] - time_ms, buf_testTime[1] - time_ms, diff);

    //printf("%f\n", bias);
    Vector3 resultPos = buf_testPos[0] * (1.0f - bias) + buf_testPos[1] * bias;
    cameraNode->SetPosition(resultPos, false);
  */

  cameraNode->SetRotation(fetchedbuf_cameraNodeOrientation, false);
  camera->SetFOV(fetchedbuf_cameraFOV);
  camera->SetCapping(fetchedbuf_cameraNearCap, fetchedbuf_cameraFarCap);

  if (!GetPause()) {
    if (GetDebugMode() == e_DebugMode_AI && GetDebugOverlay()) {
      int contextW, contextH, bpp;  // context
      GetScene2D()->GetContextSize(contextW, contextH, bpp);
      // fade out effect
      GetDebugOverlay()->SetAlpha(0.5f);
    }

    /*
        // side view hack
        Quaternion rot;
        rot.SetAngleAxis(pi * 0.5, Vector3(1, 0, 0));
        camera->SetPosition(Vector3(0, 0, 0), false);
        camera->SetRotation(rot, false);
        cameraNode->SetRotation(QUATERNION_IDENTITY, false);
        cameraNode->SetPosition(Vector3(0, -60, 1), false);
        camera->SetFOV(2);
    */

    ball->Put();
    teams[0]->Put();
    teams[1]->Put();
    officials->Put();

  } else {  // pause
    ProcessReplayMessages();
  }

  GetDynamicNode()->RecursiveUpdateSpatialData(e_SpatialDataType_Both);

  if (!pause) {
    teams[0]->Put2D();
    teams[1]->Put2D();

    // if (buf_actualTime_ms % 100 == 0) { // a better way would be to count iterations (this modulo
    // is irregular since not all process runs are put)
    //  clock

    int seconds = (int)(fetchedbuf_matchTime_ms / 1000.0) % 60;
    int minutes = (int)(fetchedbuf_matchTime_ms / 60000.0);

    std::string timeStr = "";
    if (minutes < 10)
      timeStr += "0";
    timeStr += int_to_str(minutes);
    timeStr += ":";
    if (seconds < 10)
      timeStr += "0";
    timeStr += int_to_str(seconds);
    const int added = addedMinutes;
    if (added > 0)
      timeStr += " +" + int_to_str(added);
    scoreboard->SetTimeStr(timeStr);
    //}
    scoreboard->SetGoalCount(0, matchData->GetGoalCount(0));
    scoreboard->SetGoalCount(1, matchData->GetGoalCount(1));

    bool toggleStats = false;
    {
      std::lock_guard<std::mutex> lock(hudRequestMutex);
      if (hasPendingMessage) {
        messageCaption->SetCaption(pendingMessage);
        const float w = messageCaption->GetTextWidthPercent();
        messageCaption->SetPosition(50.0f - w * 0.5f, 7.2f);
        messageCaption->Show();
        messageCaptionRemoveTime_ms = fetchedbuf_actualTime_ms + pendingMessageTime_ms;
        hasPendingMessage = false;
      }
      toggleStats = pendingStatsToggle;
      pendingStatsToggle = false;
    }
    if (toggleStats) {
      if (statsOverlay->IsVisible()) {
        statsOverlay->Hide();
      } else {
        statsOverlay->UpdateStats();
        statsOverlay->Show();
      }
    }

    if (statsOverlay->IsVisible())
      statsOverlay->UpdateStats();

    if (messageCaptionRemoveTime_ms <= fetchedbuf_actualTime_ms)
      messageCaption->Hide();

    // radar & player HUD

    radar->Put();
    if (playerHUD) {
      playerHUD->Put();
    }

    if (tacticsDebug) {
      tacticsDebug->Redraw();
    }

    UpdateGoalNetting(GetBall()->BallTouchesNet());

    // replay
    CaptureReplayFrame(fetchedbuf_actualTime_ms + fetchedbuf_timeDelta);

    if (GetDebugMode() == e_DebugMode_AI && GetDebugOverlay())
      GetDebugOverlay()->OnChange();

  } else {
    teams[0]->Hide2D();
    teams[1]->Hide2D();
  }
}

boost::intrusive_ptr<Node> Match::GetDynamicNode() {
  return dynamicNode;
}

void Match::ApplyReplayFrame(unsigned long replayTime_ms) {
  for (unsigned int i = 0; i < replay.size(); i++) {
    /* todo: smoothing
    std::map<unsigned long, ReplayFrame>::iterator iter1 = replay.at(i).frames.find(first_ms);
    if (iter1 == replay.at(i).frames.end()) printf("FRAME NOT FOUND, SHOULD NOT HAPPEN AAARGHH\n");
    std::map<unsigned long, ReplayFrame>::iterator iter2 = replay.at(i).frames.find(last_ms);
    if (iter2 == replay.at(i).frames.end()) printf("FRAME NOT FOUND, SHOULD NOT HAPPEN AAARGHH\n");
    */

    blunted::circular_buffer<ReplaySpatialFrame>::iterator iter = replay.at(i)->frames.begin();
    while (iter != replay.at(i)->frames.end()) {
      if (iter->frameTime_ms >= replayTime_ms) {
        blunted::circular_buffer<ReplaySpatialFrame>::iterator iterPrev = iter;
        if (iterPrev != replay.at(i)->frames.begin())
          iterPrev--;
        const ReplaySpatialFrame& frame1 = *iterPrev;  //->frames.at(frame - 1);
        const ReplaySpatialFrame& frame2 = *iter;      //->frames.at(frame);
        int count = frame2.frameTime_ms - frame1.frameTime_ms;
        int offset = replayTime_ms - frame1.frameTime_ms;
        if (count == 0)
          count = 1;  // never divide by zero, will implode universe
        float bias = (float)offset / (float)count;
        // printf("bias: %f\n", bias);

        replay.at(i)->spatial->SetPosition(frame1.position * (1.0f - bias) + frame2.position * bias,
                                           false);
        // frame1.orientation.MakeSameNeighborhood(frame2.orientation); only needed for Lerp
        replay.at(i)->spatial->SetRotation(
            frame1.orientation.GetSlerped(bias, frame2.orientation).GetNormalized(), false);
        replay.at(i)->spatial->RecursiveUpdateSpatialData(e_SpatialDataType_Both);
        break;
      }
      iter++;
    }
  }

  std::vector<Player*> players;
  GetActiveTeamPlayers(0, players);
  GetActiveTeamPlayers(1, players);
  for (unsigned int i = 0; i < players.size(); i++) {
    players.at(i)->UpdateFullbodyNodes();
  }
  std::vector<PlayerBase*> playerOfficials;
  GetOfficialPlayers(playerOfficials);
  for (unsigned int i = 0; i < playerOfficials.size(); i++) {
    playerOfficials.at(i)->UpdateFullbodyNodes();
  }

  blunted::circular_buffer<ReplayBallTouchesNetFrame>::iterator iter =
      replayBallTouchesNetFrames.begin();
  while (iter != replayBallTouchesNetFrames.end()) {
    if (iter->frameTime_ms >= replayTime_ms) {
      bool ballTouchesNet = (*iter).ballTouchesNet;
      UpdateGoalNetting(ballTouchesNet);
      break;
    }
    iter++;
  }
}

void Match::GetReplaySpatials(std::list<boost::intrusive_ptr<Spatial>>& spatials) {
  spatials.push_back(teams[0]->GetSceneNode());
  teams[0]->GetSceneNode()->GetSpatials(spatials);
  spatials.push_back(teams[1]->GetSceneNode());
  teams[1]->GetSceneNode()->GetSpatials(spatials);
  spatials.push_back(ball->GetBallGeom());
  spatials.push_back(GetGreenDebugPilon());
  spatials.push_back(GetBlueDebugPilon());
  spatials.push_back(GetYellowDebugPilon());
  spatials.push_back(GetRedDebugPilon());
  spatials.push_back(GetSmallDebugCircle1());
  spatials.push_back(GetSmallDebugCircle2());
  spatials.push_back(GetLargeDebugCircle());
  spatials.push_back(officials->GetYellowCardGeom());
  spatials.push_back(officials->GetRedCardGeom());

  std::vector<Player*> players;
  GetActiveTeamPlayers(0, players);
  GetActiveTeamPlayers(1, players);
  for (unsigned int i = 0; i < players.size(); i++) {
    spatials.push_back(players.at(i)->GetHumanoidNode());
    players.at(i)->GetHumanoidNode()->GetSpatials(spatials);
  }
  std::vector<PlayerBase*> playerOfficials;
  GetOfficialPlayers(playerOfficials);
  for (unsigned int i = 0; i < playerOfficials.size(); i++) {
    spatials.push_back(playerOfficials.at(i)->GetHumanoidNode());
    playerOfficials.at(i)->GetHumanoidNode()->GetSpatials(spatials);
  }
}

void Match::CaptureReplayFrame(unsigned long replayTime_ms) {
  for (unsigned int i = 0; i < replay.size(); i++) {
    Vector3 pos = replay.at(i)->spatial->GetPosition();
    Quaternion orient = replay.at(i)->spatial->GetRotation();

    ReplaySpatialFrame frame;
    frame.frameTime_ms = replayTime_ms;
    frame.position = pos;
    frame.orientation = orient;
    replay.at(i)->frames.push_back(frame);
  }

  ReplayBallTouchesNetFrame ballTouchesNetFrame;
  ballTouchesNetFrame.frameTime_ms = replayTime_ms;
  ballTouchesNetFrame.ballTouchesNet = GetBall()->BallTouchesNet();
  replayBallTouchesNetFrames.push_back(ballTouchesNetFrame);
}

bool Match::CheckForGoal(signed int side) {
  if (fabs(ball->Predict(10).coords[0]) < pitchHalfW - 1.0)
    return false;

  Line line;
  line.SetVertex(0, previousBallPos);
  line.SetVertex(1, ball->Predict(0));

  Triangle goal1;
  goal1.SetVertex(0, Vector3((pitchHalfW + lineHalfW + 0.11f) * side, 3.7f, 0));
  goal1.SetVertex(1, Vector3((pitchHalfW + lineHalfW + 0.11f) * side, -3.7f, 0));
  goal1.SetVertex(2, Vector3((pitchHalfW + lineHalfW + 0.11f) * side, 3.7f, 2.5f));
  goal1.SetNormals(Vector3(-side, 0, 0));
  Triangle goal2;
  goal2.SetVertex(0, Vector3((pitchHalfW + lineHalfW + 0.11f) * side, -3.7f, 0));
  goal2.SetVertex(1, Vector3((pitchHalfW + lineHalfW + 0.11f) * side, -3.7f, 2.5f));
  goal2.SetVertex(2, Vector3((pitchHalfW + lineHalfW + 0.11f) * side, 3.7f, 2.5f));
  goal2.SetNormals(Vector3(-side, 0, 0));

  // match->SetDebugPilon(Vector3(55 * side, 3.66, 2.44));
  // match->SetDebugPilon2(line.GetVertex(1));

  Vector3 intersectVec;
  bool intersect = goal1.IntersectsLine(line, intersectVec);
  if (!intersect) {
    intersect = goal2.IntersectsLine(line, intersectVec);
  }

  // extra check: ball could have gone 'in' via the side netting, if line begin == inside pitch, but
  // outside of post, and line end == in goal. disallow!
  if (fabs(previousBallPos.coords[1]) > 3.7 &&
      fabs(previousBallPos.coords[0]) > pitchHalfW - lineHalfW - 0.11)
    return false;

  if (intersect)
    return true;
  else
    return false;
}

void Match::CalculateBestPossessionTeamID() {
  if (GetBallRetainer() != 0) {
    int retainTeamID = GetBallRetainer()->GetTeamID();
    bestPossessionTeamID = retainTeamID;
  } else {
    int bestTime_ms[2] = {100000, 100000};
    for (int teamID = 0; teamID < 2; teamID++) {
      bestTime_ms[teamID] = teams[teamID]->GetTimeNeededToGetToBall_ms();
    }

    if (bestTime_ms[0] < bestTime_ms[1])
      bestPossessionTeamID = 0;
    else if (bestTime_ms[0] > bestTime_ms[1])
      bestPossessionTeamID = 1;
    else if (bestTime_ms[0] == bestTime_ms[1])
      bestPossessionTeamID = -1;
  }
}

void Match::CheckHumanoidCollisions() {
  std::vector<Player*> players;

  GetTeam(0)->GetActivePlayers(players);
  GetTeam(1)->GetActivePlayers(players);

  // outer vectors index == players[] index
  std::vector<std::vector<PlayerBounce>> playerBounces;

  // insert an empty entry for every player
  for (unsigned int i1 = 0; i1 < players.size(); i1++) {
    std::vector<PlayerBounce> bounce;
    playerBounces.push_back(bounce);
  }

  // check each combination of humanoids once
  for (unsigned int i1 = 0; i1 < players.size() - 1; i1++) {
    for (unsigned int i2 = i1 + 1; i2 < players.size(); i2++) {
      Vector3 tripVec1, tripVec2;
      CheckHumanoidCollision(players.at(i1), players.at(i2), playerBounces.at(i1),
                             playerBounces.at(i2));
    }
  }

  // do bouncy magic
  for (unsigned int i1 = 0; i1 < players.size(); i1++) {
    float totalForce = 0.0f;

    // if (playerBounces.at(i1).size() > 0) printf("  player %i.. ", players.at(i1)->GetID());

    for (unsigned int i2 = 0; i2 < playerBounces.at(i1).size(); i2++) {
      const PlayerBounce& bounce = playerBounces.at(i1).at(i2);
      totalForce += bounce.force;
    }

    if (totalForce > 0.0f) {
      // if (playerBounces.at(i1).size() > 0) printf("%f, %f; ", totalBias, multiplier);

      Vector3 bounceVec;
      for (unsigned int i2 = 0; i2 < playerBounces.at(i1).size(); i2++) {
        const PlayerBounce& bounce = playerBounces.at(i1).at(i2);
        bounceVec += (bounce.opp->GetMovement() - players.at(i1)->GetMovement()) * bounce.force *
                     (bounce.force / totalForce);

        // //SetGreenDebugPilon(bounce.opp->GetPosition() + bounce.opp->GetMovement());
        // if (players.at(i1)->GetTeamID() == 0) {
        //   SetRedDebugPilon(players.at(i1)->GetPosition() + players.at(i1)->GetMovement());
        // } else {
        //   SetGreenDebugPilon(players.at(i1)->GetPosition() + players.at(i1)->GetMovement());
        // }
      }

      // if (playerBounces.at(i1).size() > 0) printf("\n");
      //  okay, accumulated all, now distribute them in normalized fashion
      players.at(i1)->OffsetPosition(bounceVec * 0.01f * 1.0f);
      // printf("moving player %i\n", i1);
    }
  }
}

void Match::CheckHumanoidCollision(Player* p1, Player* p2, std::vector<PlayerBounce>& p1Bounce,
                                   std::vector<PlayerBounce>& p2Bounce) {
  float distanceFactor = 0.72f;
  float bouncePlayerRadius = 0.5f * distanceFactor;
  float similarPlayerRadius = 0.8f * distanceFactor;
  float similarExp = 0.2f;           // 0.8f;
  float similarForceFactor = 0.25f;  // 0.5f would be the full effect

  Vector3 p1pos = p1->GetPosition();
  Vector3 p2pos = p2->GetPosition();

  float distance = (p1pos - p2pos).GetLength();

  Vector3 p1movement = p1->GetMovement();
  Vector3 p2movement = p2->GetMovement();
  assert(p1movement.coords[2] == 0.0f);
  assert(p2movement.coords[2] == 0.0f);

  float bounceBias = 0.0f;
  Vector3 bounceVec;
  float p1backFacing = 0.5f;
  float p2backFacing = 0.5f;

  if (distance < bouncePlayerRadius * 2.0f ||
      distance < (bouncePlayerRadius + similarPlayerRadius) * 2.0f) {
    bounceVec = (p1pos - p2pos).GetNormalized(Vector3(0, -1, 0));

    /*
        // skew a bit so the bounce is mostly sideways from possession player - this way, players
       are more likely to walk side by side in ball battles instead of behind each other if (p1 ==
       GetDesignatedPossessionPlayer() || p2 == GetDesignatedPossessionPlayer()) {
          //radian angle = GetDesignatedPossessionPlayer()->GetDirectionVec().GetAngle2D();
          radian angle =
       GetBall()->GetMovement().Get2D().GetNormalized(GetDesignatedPossessionPlayer()->GetDirectionVec()).GetAngle2D();
          bounceVec.Rotate2D(-angle);
          bounceVec.coords[0] *= 0.5f;
          bounceVec.Rotate2D(angle);
          bounceVec.Normalize();
        }
    */

    // back facing
    Vector3 p1facing = p1->GetDirectionVec().GetRotated2D(p1->GetRelBodyAngle() * 0.7f);
    Vector3 p2facing = p2->GetDirectionVec().GetRotated2D(p2->GetRelBodyAngle() * 0.7f);
    p1backFacing = clamp(p1facing.GetDotProduct(bounceVec) * 0.5f + 0.5f, 0.0f,
                         1.0f);  // 0 .. 1 == worst .. best
    p2backFacing = clamp(p2facing.GetDotProduct(-bounceVec) * 0.5f + 0.5f, 0.0f, 1.0f);

    if (distance < bouncePlayerRadius * 2.0f) {
      bounceBias += p1backFacing * 0.8f;
      bounceBias -= p2backFacing * 0.8f;

      // velocity, faster is worse
      float p1velocity = p1->GetFloatVelocity();
      float p2velocity = p2->GetFloatVelocity();
      bounceBias -= clamp(((p1velocity - p2velocity) / sprintVelocity) * 0.2f, -0.2f, 0.2f);

      if (p1->TouchPending() && p1->GetCurrentFunctionType() == e_FunctionType_Interfere)
        bounceBias += 0.1f + 0.4f * p1->GetStat("technical_standingtackle");
      if (p1->TouchPending() && p1->GetCurrentFunctionType() == e_FunctionType_Sliding)
        bounceBias += 0.1f + 0.4f * p1->GetStat("technical_slidingtackle");
      if (p2->TouchPending() && p2->GetCurrentFunctionType() == e_FunctionType_Interfere)
        bounceBias -= 0.1f + 0.4f * p2->GetStat("technical_standingtackle");
      if (p2->TouchPending() && p2->GetCurrentFunctionType() == e_FunctionType_Sliding)
        bounceBias -= 0.1f + 0.4f * p2->GetStat("technical_slidingtackle");

      // problem is, once possession is lost (usually directly after ball is touched), bias may turn
      // around the other way. (well, maybe that's not a problem. dunno.) if (p1->HasPossession() ==
      // true) bounceBias -= 0.3f; if (p2->HasPossession() == true) bounceBias += 0.3f;

      if (p1 == GetDesignatedPossessionPlayer())
        bounceBias += 0.4f;
      if (p2 == GetDesignatedPossessionPlayer())
        bounceBias -= 0.4f;

      // closest to ball
      if (p1 == p1->GetTeam()->GetDesignatedTeamPossessionPlayer() &&
          p2 == p2->GetTeam()->GetDesignatedTeamPossessionPlayer()) {
        float p1BallDistance = (GetBall()->Predict(10).Get2D() - p1->GetPosition()).GetLength();
        float p2BallDistance = (GetBall()->Predict(10).Get2D() - p2->GetPosition()).GetLength();
        float ballDistanceDiffFactor =
            clamp(std::min(p2BallDistance, 1.2f) - std::min(p1BallDistance, 1.2f), -0.6f, 0.6f) *
            1.0f;  // std::min is cap so difference won't matter if ball is far away (so only used
                   // in battles about the ball)
        bounceBias += ballDistanceDiffFactor;
      }

      bounceBias += p1->GetStat("physical_balance") * 1.0f;
      bounceBias -= p2->GetStat("physical_balance") * 1.0f;

      bounceBias = clamp(bounceBias, -1.0f, 1.0f);
      bounceBias *= 0.5f;

      // convert bounceBias to 0 .. 1 instead of -1 .. 1
      float bounceBias0to1 = bounceBias * 0.5f + 0.5f;
      // bounceBias0to1 = curve(bounceBias0to1, 0.5f); // more binary

      Vector3 offset1 = (p1pos - p2pos).GetNormalized(0) * (bouncePlayerRadius - distance * 0.5f) *
                        (1.0f - bounceBias0to1) * 2.0f;
      Vector3 offset2 = (p2pos - p1pos).GetNormalized(0) * (bouncePlayerRadius - distance * 0.5f) *
                        bounceBias0to1 * 2.0f;

      // slow down on contact
      /*
      Vector3 averageMomentum = (p1movement + p2movement) * 0.5f;
      offset1 -= averageMomentum * 0.001f;
      offset2 -= averageMomentum * 0.001f;
      */

      // make players snap to the side of opponents (rather, just a bit in front of them too)
      // todo: make less binary, and more based on stats. maybe make this whole push/pull thing a
      // separate system?

      if (GetDesignatedPossessionPlayer() == p2 && p2->HasPossession()) {
        Vector3 p2_leftside =
            p2pos + p2->GetDirectionVec().GetRotated2D(0.3f * pi) * bouncePlayerRadius * 2;
        Vector3 p2_rightside =
            p2pos + p2->GetDirectionVec().GetRotated2D(-0.3f * pi) * bouncePlayerRadius * 2;
        float p1_to_p2_left = (p1pos - p2_leftside).GetLength();
        float p1_to_p2_right = (p1pos - p2_rightside).GetLength();
        Vector3 p2side = p1_to_p2_left < p1_to_p2_right ? p2_leftside : p2_rightside;
        // SetYellowDebugPilon(p2side);
        offset1 +=
            (p2side - p1pos).GetNormalizedMax(0.01f) * p1->GetStat("physical_balance") * 0.3f;
      }

      else if (GetDesignatedPossessionPlayer() == p1 && p1->HasPossession()) {
        Vector3 p1_leftside =
            p1pos + p1->GetDirectionVec().GetRotated2D(0.3f * pi) * bouncePlayerRadius * 2;
        Vector3 p1_rightside =
            p1pos + p1->GetDirectionVec().GetRotated2D(-0.3f * pi) * bouncePlayerRadius * 2;
        float p2_to_p1_left = (p2pos - p1_leftside).GetLength();
        float p2_to_p1_right = (p2pos - p1_rightside).GetLength();
        Vector3 p1side = p2_to_p1_left < p2_to_p1_right ? p1_leftside : p1_rightside;
        // SetRedDebugPilon(p1side);
        offset2 +=
            (p1side - p2pos).GetNormalizedMax(0.01f) * p2->GetStat("physical_balance") * 0.3f;
      }

      // can not bump faster than sprint
      offset1.NormalizeMax(sprintVelocity * 0.01f);
      offset2.NormalizeMax(sprintVelocity * 0.01f);

      p1->OffsetPosition(offset1);
      p2->OffsetPosition(offset2);
    }

    // take over each others movement a bit (precalc phase)

    float similarBias = 0.0f;

    if (similarForceFactor > 0.0f && distance < (bouncePlayerRadius + similarPlayerRadius) * 2.0f) {
      float shellDistance = std::max(0.0f, distance - bouncePlayerRadius * 2.0f);

      bool verbose = false;
      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("similarbias: ");

      similarBias += p1backFacing * 0.8f;
      similarBias -= p2backFacing * 0.8f;

      // velocity, faster is worse
      float p1velocity = p1->GetFloatVelocity();
      float p2velocity = p2->GetFloatVelocity();
      similarBias -= clamp(((p1velocity - p2velocity) / sprintVelocity) * 0.2f, -0.2f, 0.2f);

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("backfacing: %f; ", similarBias);

      if (p1 == GetDesignatedPossessionPlayer())
        similarBias += 0.6f;
      if (p2 == GetDesignatedPossessionPlayer())
        similarBias -= 0.6f;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("designated: %f; ", similarBias);

      // closest to ball
      if (p1 == p1->GetTeam()->GetDesignatedTeamPossessionPlayer() &&
          p2 == p2->GetTeam()->GetDesignatedTeamPossessionPlayer()) {
        float p1BallDistance = (GetBall()->Predict(10).Get2D() - p1->GetPosition()).GetLength();
        float p2BallDistance = (GetBall()->Predict(10).Get2D() - p2->GetPosition()).GetLength();
        float ballDistanceDiffFactor =
            clamp(std::min(p2BallDistance, 1.2f) - std::min(p1BallDistance, 1.2f), -0.6f, 0.6f) *
            1.0f;  // std::min is cap so difference won't matter if ball is far away (so only used
                   // in battles about the ball)
        similarBias += ballDistanceDiffFactor;
      }

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("ball closeness: %f; ", similarBias);

      similarBias += p1->GetStat("physical_balance") * 1.0f;
      similarBias -= p2->GetStat("physical_balance") * 1.0f;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("balance stat: %f; ", similarBias);

      similarBias = clamp(similarBias, -1.0f, 1.0f);
      similarBias *= 0.9f;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("result: %f\n", similarBias);

      float similarForce = clamp(1.0f - (shellDistance / (similarPlayerRadius * 2.0f)), 0.0f, 1.0f);
      similarForce = pow(similarForce, similarExp);
      similarForce *= similarForceFactor;

      assert(similarForce >= 0.0f && similarForce <= 1.0f);

      float similarBias0to1 = similarBias * 0.5f + 0.5f;

      PlayerBounce player1Bounce;
      player1Bounce.opp = p2;
      player1Bounce.force = similarForce * (1.0f - similarBias0to1);
      p1Bounce.push_back(player1Bounce);

      PlayerBounce player2Bounce;
      player2Bounce.opp = p1;
      player2Bounce.force = similarForce * similarBias0to1;
      p2Bounce.push_back(player2Bounce);
    }

    // u b trippin?

    if (distance < bouncePlayerRadius * 2.0f) {
      bool verbose = false;
      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("trip sensitivity: ");

      float p1sensitivity = 0.0f;
      float p2sensitivity = 0.0f;

      p1sensitivity += (1.0f - p1backFacing) * 1.0f;
      p2sensitivity += (1.0f - p2backFacing) * 1.0f;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("backfacing: %f - %f; ", p1sensitivity, p2sensitivity);

      // velocity, faster is worse
      float p1velocity = p1->GetFloatVelocity();
      float p2velocity = p2->GetFloatVelocity();
      p1sensitivity += NormalizedClamp(p1velocity, idleVelocity, sprintVelocity) * 1.0f;
      p2sensitivity += NormalizedClamp(p2velocity, idleVelocity, sprintVelocity) * 1.0f;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("velocity: %f - %f; ", p1sensitivity, p2sensitivity);

      if (p1->HasBestPossession() == true)
        p1sensitivity += 1.0f;
      if (p2->HasBestPossession() == true)
        p2sensitivity += 1.0f;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("haspossession: %f - %f; ", p1sensitivity, p2sensitivity);

      float balanceWeight = 3.0f;
      p1sensitivity += (1.0f - p1->GetStat("physical_balance") * 1.0f) * balanceWeight;
      p2sensitivity += (1.0f - p2->GetStat("physical_balance") * 1.0f) * balanceWeight;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("balance: %f - %f; ", p1sensitivity, p2sensitivity);

      p1sensitivity += clamp(p1->GetDecayingPositionOffsetLength() * 10.0f, 0.0f, 1.0f);
      p2sensitivity += clamp(p2->GetDecayingPositionOffsetLength() * 10.0f, 0.0f, 1.0f);

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("decposoffset: %f - %f", p1sensitivity, p2sensitivity);

      // penetration
      float penetrationWeight = 6.0f;
      float penetration = ((p1->GetPosition() + p1->GetMovement() * 0.03f) -
                           (p2->GetPosition() + p2->GetMovement() * 0.03f))
                              .GetLength();
      // if (p1->GetDebug() || p2->GetDebug()) printf("penetration: %f\n", pow(1.0f -
      // NormalizedClamp(penetration, 0.0f, bouncePlayerRadius * 2.0f), 0.4f));
      p1sensitivity +=
          pow(1.0f - NormalizedClamp(penetration, 0.0f, bouncePlayerRadius * 2.0f), 0.4f) *
          penetrationWeight;
      p2sensitivity +=
          pow(1.0f - NormalizedClamp(penetration, 0.0f, bouncePlayerRadius * 2.0f), 0.4f) *
          penetrationWeight;

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("penetration: %f - %f\n", p1sensitivity, p2sensitivity);

      // ball proximity (usually means: stability is less because we sacrifice balance to control
      // the ball)
      float p1BallDistance = (GetBall()->Predict(10).Get2D() - p1->GetPosition()).GetLength();
      float p2BallDistance = (GetBall()->Predict(10).Get2D() - p2->GetPosition()).GetLength();
      p1sensitivity += 1.0f - NormalizedClamp(p1BallDistance, 0.0f, 0.7f);
      p2sensitivity += 1.0f - NormalizedClamp(p2BallDistance, 0.0f, 0.7f);

      if ((p1->GetDebug() || p2->GetDebug()) && verbose)
        printf("ball proximity: %f - %f\n", p1sensitivity, p2sensitivity);

      // divided by elements active
      p1sensitivity /= 5.0f + balanceWeight + penetrationWeight;
      p2sensitivity /= 5.0f + balanceWeight + penetrationWeight;

      float trip0threshold = 0.38f;
      float trip1threshold = 0.48f;
      float trip2threshold = 0.58f;

      if (p1sensitivity > trip0threshold) {
        int tripType = 0;
        if (p1sensitivity > trip1threshold)
          tripType = 1;
        if (p1sensitivity > trip2threshold)
          tripType = 2;
        if (tripType > 0) {
          p1->TripMe((p1->GetMovement() * 0.1f + p2->GetMovement() * 0.06f + bounceVec * 1.0f)
                         .GetNormalized(bounceVec),
                     tripType);
          referee->TripNotice(p1, p2, tripType);
          p1->Injure(tripType * 0.04f);
          AddExcitementBoost(0.5f + tripType * 0.1f, 3000);
        }
      }
      if (p2sensitivity > trip0threshold) {
        int tripType = 0;
        if (p2sensitivity > trip1threshold)
          tripType = 1;
        if (p2sensitivity > trip2threshold)
          tripType = 2;
        if (tripType > 0) {
          p2->TripMe((p2->GetMovement() * 0.1f + p1->GetMovement() * 0.06f - bounceVec * 1.0f)
                         .GetNormalized(-bounceVec),
                     tripType);
          referee->TripNotice(p2, p1, tripType);
          p2->Injure(tripType * 0.04f);
          AddExcitementBoost(0.5f + tripType * 0.1f, 3000);
        }
      }

    }  // within either bump, similar or trip range
  }

  // check for tackling collisions

  int tackle = 0;
  if ((p1->GetCurrentFunctionType() == e_FunctionType_Sliding ||
       p1->GetCurrentFunctionType() == e_FunctionType_Interfere) &&
      p1->GetFrameNum() > 5 && p1->GetFrameNum() < 28)
    tackle += 1;
  if ((p2->GetCurrentFunctionType() == e_FunctionType_Sliding ||
       p2->GetCurrentFunctionType() == e_FunctionType_Interfere) &&
      p2->GetFrameNum() > 5 && p2->GetFrameNum() < 28)
    tackle += 2;
  if (distance < 2.0f && tackle > 0 && tackle < 3) {  // if tackle is 3, ignore both
    std::list<boost::intrusive_ptr<Geometry>> tacklerObjectList;
    std::list<boost::intrusive_ptr<Geometry>> victimObjectList;
    /*
    if (tackle == 0) { // todo: this way, p1 would have an advantage
      if (p1->GetCurrentFunctionType() == e_FunctionType_Trap ||
          p1->GetCurrentFunctionType() == e_FunctionType_ShortPass ||
          p1->GetCurrentFunctionType() == e_FunctionType_LongPass ||
          p1->GetCurrentFunctionType() == e_FunctionType_HighPass ||
          p1->GetCurrentFunctionType() == e_FunctionType_Shot ||
          p1->GetCurrentFunctionType() == e_FunctionType_Interfere) {
        p1->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, tacklerObjectList);
        p2->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, victimObjectList);
        p1action = true;
      }
      else if (p2->GetCurrentFunctionType() == e_FunctionType_Trap ||
               p2->GetCurrentFunctionType() == e_FunctionType_ShortPass ||
               p2->GetCurrentFunctionType() == e_FunctionType_LongPass ||
               p2->GetCurrentFunctionType() == e_FunctionType_HighPass ||
               p2->GetCurrentFunctionType() == e_FunctionType_Shot ||
               p2->GetCurrentFunctionType() == e_FunctionType_Interfere) {
        p2->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, tacklerObjectList);
        p1->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, victimObjectList);
        p2action = true;
      }
    }
    */
    if (tackle == 1) {
      p1->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, tacklerObjectList);
      p2->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, victimObjectList);
    }
    if (tackle == 2) {
      p2->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, tacklerObjectList);
      p1->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, victimObjectList);
    }

    // iterate through all body parts of tackler
    std::list<boost::intrusive_ptr<Geometry>>::iterator objIter = tacklerObjectList.begin();
    while (objIter != tacklerObjectList.end()) {
      AABB objAABB = (*objIter)->GetAABB();

      // make a tad smaller: AABBs are usually too large.
      objAABB.minxyz += 0.1f;
      objAABB.maxxyz -= 0.1f;

      std::list<boost::intrusive_ptr<Geometry>>::iterator victimIter = victimObjectList.begin();
      while (victimIter != victimObjectList.end()) {
        std::string bodyPartName = (*victimIter)->GetName();
        if (bodyPartName == "left_foot" || bodyPartName == "right_foot" ||
            bodyPartName == "left_lowerleg" || bodyPartName == "right_lowerleg"
            /*bodyPartName == "left_upperleg" || bodyPartName == "right_upperleg"*/) {
          if (objAABB.Intersects((*victimIter)->GetAABB())) {
            // printf("HIT: %s hits %s\n", (*objIter)->GetName().c_str(),
            // (*victimIter)->GetName().c_str());

            if (tackle == 1) {
              if (p1->GetFrameNum() > 10 && p1->GetFrameNum() < p1->GetFrameCount() - 6) {
                Vector3 tripVec = p2->GetDirectionVec();
                int tripType = 3;  // sliding
                if (p1->GetCurrentFunctionType() == e_FunctionType_Interfere)
                  tripType = 1;  // was 2
                p2->TripMe(tripVec, tripType);
                referee->TripNotice(p2, p1, tripType);
                AddExcitementBoost(tripType == 3 ? 0.55f : 0.35f, tripType == 3 ? 2200 : 1500);
              }
            }
            if (tackle == 2) {
              if (p2->GetFrameNum() > 10 && p2->GetFrameNum() < p2->GetFrameCount() - 6) {
                Vector3 tripVec = p1->GetDirectionVec();
                int tripType = 3;  // sliding
                if (p2->GetCurrentFunctionType() == e_FunctionType_Interfere)
                  tripType = 1;  // was 2
                p1->TripMe(tripVec, tripType);
                referee->TripNotice(p1, p2, tripType);
                AddExcitementBoost(tripType == 3 ? 0.55f : 0.35f, tripType == 3 ? 2200 : 1500);
              }
            }
            break;
          }
        }

        victimIter++;
      }

      objIter++;
    }
  }
}

void Match::CheckBallCollisions() {
  // todo: rewrite this function, this SHIT is UNREADABLE!!!111 olololololo

  // printf("%i - %i hihi\n", actualTime_ms, lastBodyBallCollisionTime_ms + 150);
  if (actualTime_ms <= lastBodyBallCollisionTime_ms + 150)
    return;

  std::vector<Player*> players;
  GetTeam(0)->GetActivePlayers(players);
  GetTeam(1)->GetActivePlayers(players);

  std::list<boost::intrusive_ptr<Geometry>> objectList;
  Vector3 bounceVec;
  float bias = 0.0;
  int bounceCount =
      0;  // this shit is shit, average properly in combination with bias or something like that
  float tackleBallExcitement = 0.0f;

  // printf("lasttouchbias: %f, isnul?: %s\n", GetLastTouchBias(200), GetLastTouchBias(200) == 0.0f
  // ? "true" : "false");
  for (int i = 0; i < (signed int)players.size(); i++) {
    bool biggestRatio = false;
    int teamID = players[i]->GetTeam()->GetID();

    int touchTimeThreshold_ms = 200;  // 700;
    float oppLastTouchBias = GetTeam(abs(teamID - 1))->GetLastTouchBias(touchTimeThreshold_ms);
    float lastTouchBias = players[i]->GetLastTouchBias(touchTimeThreshold_ms);
    float oppLastTouchBiasLong = GetTeam(abs(teamID - 1))->GetLastTouchBias(1600);

    if (lastTouchBias <= 0.01f &&
        oppLastTouchBias >
            0.01f /* && ballTowardsPlayer*/) {  // cannot collide if opp didn't recently touch ball
                                                // (we would be able to predict ball by then), or if
                                                // player itself already did (to overcome the
                                                // 'perpetuum collision' problem, and to allow for
                                                // 'controlled ball collisions' in humanoid class)

      bool collisionAnim = false;
      if (players[i]->GetCurrentFunctionType() == e_FunctionType_Movement ||
          players[i]->GetCurrentFunctionType() == e_FunctionType_Trip ||
          players[i]->GetCurrentFunctionType() == e_FunctionType_Sliding ||
          players[i]->GetCurrentFunctionType() == e_FunctionType_Interfere ||
          players[i]->GetCurrentFunctionType() == e_FunctionType_Deflect)
        collisionAnim = true;
      bool onlyWhenDirectionChangedUnexpectedly = false;
      if (players[i]->GetCurrentFunctionType() == e_FunctionType_Interfere ||
          players[i]->GetCurrentFunctionType() == e_FunctionType_Deflect)
        onlyWhenDirectionChangedUnexpectedly = true;

      bool directionChangedUnexpectedly = false;
      if (onlyWhenDirectionChangedUnexpectedly) {
        float unexpectedDistance =
            (GetMentalImage(players[i]->GetController()->GetReactionTime_ms() +
                            players[i]->GetFrameNum() * 10)
                 ->GetBallPrediction(1000) -
             GetBall()->Predict(1000))
                .GetLength();  // mental image from when the anim began
        if (unexpectedDistance > 0.5f)
          directionChangedUnexpectedly = true;
      }
      // todo: this is the temp workaround version
      // if (onlyWhenDirectionChangedUnexpectedly) directionChangedUnexpectedly = true;

      if (Verbose())
        if (players[i]->GetCurrentFunctionType() == e_FunctionType_Deflect) {
          printf("onlyWhenDirectionChangedUnexpectedly: %i, directionChangedUnexpectedly: %i\n",
                 onlyWhenDirectionChangedUnexpectedly, directionChangedUnexpectedly);
        }

      if (collisionAnim && !players[i]->HasUniquePossession() &&
          (onlyWhenDirectionChangedUnexpectedly == directionChangedUnexpectedly)) {
        float boundingBoxSizeOffset =
            -0.1f;  // fake a big AABB for more blocking fun, or a small one for less bouncy bounce
        if (!players[i]->HasPossession())
          boundingBoxSizeOffset += 0.03f;
        else
          boundingBoxSizeOffset -= 0.03f;

        if (players[i]->GetCurrentFunctionType() == e_FunctionType_Sliding ||
            players[i]->GetCurrentFunctionType() == e_FunctionType_Interfere) {
          boundingBoxSizeOffset += 0.1f;
        }
        if (players[i]->GetCurrentFunctionType() == e_FunctionType_Deflect) {
          boundingBoxSizeOffset += 0.2f;
        }

        if (((players[i]->GetPosition() + Vector3(0, 0, 0.8f)) - ball->Predict(0)).GetLength() <
            2.5f) {  // premature optimization is the root of all evil :D
          players[i]->GetHumanoidNode()->GetObjects(e_ObjectType_Geometry, objectList);

          std::list<boost::intrusive_ptr<Geometry>>::iterator objIter = objectList.begin();
          while (objIter != objectList.end()) {
            AABB objAABB = (*objIter)->GetAABB();
            float ballRadius = 0.11f + boundingBoxSizeOffset;
            if (objAABB.Intersects(ball->Predict(0), ballRadius)) {
              if (Verbose())
                printf("HIT: %s\n", (*objIter)->GetName().c_str());

              if (players[i] == players[i]->GetTeam()->GetDesignatedTeamPossessionPlayer() &&
                  GetLastTouchBias(200) < 0.01f) {  // todo: use reaction time stat

                players[i]->TriggerControlledBallCollision();

              } else {
                // todonow: average bouncevec and bias together per hit
                float movementBias = oppLastTouchBias * 0.8f + 0.2f;
                bounceVec += (ball->Predict(0) - (*objIter)->GetDerivedPosition())
                                     .GetNormalized(Vector3(0)) *
                                 movementBias +
                             players[i]->GetMovement() * (1.0f - movementBias);
                bounceCount++;
                players[i]->GetTeam()->SetLastTouchPlayer(players[i], e_TouchType_Accidental);
                if (players[i]->GetCurrentFunctionType() == e_FunctionType_Sliding)
                  tackleBallExcitement = std::max(tackleBallExcitement, 0.35f);
                else if (players[i]->GetCurrentFunctionType() == e_FunctionType_Interfere)
                  tackleBallExcitement = std::max(tackleBallExcitement, 0.22f);
                Vector3 aabbCenter;
                objAABB.GetCenter(aabbCenter);
                bias += (1.0f - clamp(((ball->Predict(0) - aabbCenter).GetLength() - ballRadius) /
                                          objAABB.GetRadius(),
                                      0.0f, 1.0f)) *
                            0.9f +
                        0.1f;
              }
            }

            objIter++;
          }
        }
      }
    }
  }

  if (bias > 0.0f) {
    bounceVec /= (bounceCount * 1.0f);
    bounceVec.coords[2] *= 0.6f;
    bounceVec.Normalize();
    Vector3 currentMovement = ball->GetMovement();
    Vector3 fullCollisionVec = (bounceVec * 6.0f) +
                               (bounceVec * currentMovement.GetLength() * 0.6f) +
                               (currentMovement * -0.2f);
    bias = clamp(bias, 0.0f, 1.0f);
    bias = bias * 0.5f + 0.5f;
    Vector3 resultVector = fullCollisionVec * bias + currentMovement * (1.0f - bias);
    if (resultVector.GetLength() > currentMovement.GetLength())
      resultVector = resultVector.GetNormalized(0) * currentMovement.GetLength();
    // resultVector = resultVector.GetNormalized(0) * (currentMovement.GetLength() * 0.7f +
    // resultVector.GetLength() * 0.3f); // EXPERIMENT!
    resultVector *= 0.7f;

    ball->Touch(resultVector);
    ball->SetRotation(random(-30, 30), random(-30, 30), random(-30, 30), 0.5f * bias);
    ball->TriggerBallTouchSound(pow(NormalizedClamp(resultVector.GetLength(), 4.0f, 40.0f), 0.7f));

    if (tackleBallExcitement > 0.0f)
      AddExcitementBoost(tackleBallExcitement, 1400);

    lastBodyBallCollisionTime_ms = actualTime_ms;
  }
}

void Match::FollowCamera(Quaternion& orientation, Quaternion& nodeOrientation, Vector3& position,
                         float& FOV, const Vector3& targetPosition, float zoom) {
  orientation.SetAngleAxis(0.4f * pi, Vector3(1, 0, 0));
  nodeOrientation.SetAngleAxis(targetPosition.GetAngle2D() + 1.5 * pi, Vector3(0, 0, 1));
  position = targetPosition -
             targetPosition.Get2D().GetNormalized(Vector3(0, -1, 0)) * 10 * (1.0f / zoom) +
             Vector3(0, 0, 3);
  FOV = 60.0f;
}

void Match::SetReplayCamera(int camType, const Vector3& target, float modifierValue) {
  switch (camType) {
    // default wide view
    case 0: {
      float zoom = 1.0f + modifierValue * 0.5f;
      cameraFOV = 30 * zoom;
      cameraNodePosition = Vector3(target.coords[0], target.coords[1] - 50.0f, 20.0f);
      cameraOrientation.SetAngleAxis(0.37f * pi, Vector3(1, 0, 0));
      cameraNodeOrientation = QUATERNION_IDENTITY;
      cameraNearCap = 20.0f;
      cameraFarCap = 250.0f;
    } break;

    // behind goal
    case 1: {
      signed int side = -1;
      if (target.coords[0] > 0)
        side = 1;
      float zoom = 1.0f + modifierValue * 0.5f;
      cameraNodePosition = Vector3(70 * side, -30, 20);
      float targetDist = clamp((cameraNodePosition - target).GetLength() / 100.0f, 0.2f, 1.0f);
      cameraFOV = (56 - targetDist * 50) * zoom;
      cameraOrientation.SetAngleAxis((0.3f + targetDist * 0.15f) * pi, Vector3(1, 0, 0));
      cameraNodeOrientation.SetAngleAxis((target - cameraNodePosition).GetAngle2D() + 1.5f * pi,
                                         Vector3(0, 0, 1));
      cameraNearCap = 20.0;
      cameraFarCap = 250.0;
    } break;

    // close, rotateable
    case 2: {
      radian rot = modifierValue * pi;
      cameraNodePosition = target + Vector3(sin(rot), cos(rot), 0.18f) * 10;
      cameraFOV = 30;
      cameraOrientation.SetAngleAxis(0.45f * pi, Vector3(1, 0, 0));
      cameraNodeOrientation.SetAngleAxis((target - cameraNodePosition).GetAngle2D() + 1.5f * pi,
                                         Vector3(0, 0, 1));
      cameraNearCap = 1.0;
      cameraFarCap = 250.0;
    } break;

    // birds-eye
    case 3: {
      cameraNodePosition = target + Vector3(0, 0, 40 + modifierValue * 20);
      cameraFOV = 30;
      cameraOrientation = QUATERNION_IDENTITY;
      cameraNodeOrientation = QUATERNION_IDENTITY;
      cameraNearCap = 10.0;
      cameraFarCap = 100.0;
    } break;

    default:
      break;
  }
}

int Match::GetReplaySize_ms() {
  return replaySize_ms;
}

int Match::GetReplayCamCount() {
  return 4;
}

void Match::ProcessReplayMessages() {
  replayState.Lock();
  if (replayState->dirty) {
    // printf("dirty replay state\n");
    ApplyReplayFrame(replayState->viewTime_ms);
    Vector3 replayTarget = GetBall()->GetBallGeom()->GetDerivedPosition();
    SetReplayCamera(replayState->cam, replayTarget, replayState->modifierValue);
    replayState->dirty = false;
  }
  replayState.Unlock();
}

void Match::PrepareGoalNetting() {
  // collect vertices into nettingMeshes[0..1]
  std::vector<MaterializedTriangleMesh>& triangleMesh =
      boost::static_pointer_cast<Geometry>(goalsNode->GetObject("goals"))
          ->GetGeometryData()
          ->GetResource()
          ->GetTriangleMeshesRef();

  for (unsigned int m = 0; m < triangleMesh.size(); m++) {
    for (int i = 0; i < triangleMesh.at(m).verticesDataSize / GetTriangleMeshElementCount();
         i += 3) {
      int goalID = -1;
      if (triangleMesh.at(m).vertices[i + 0] < -pitchHalfW - 0.06f)
        goalID = 0;  // don't catch woodwork, only netting.. DIRTY HAXX
      if (triangleMesh.at(m).vertices[i + 0] > pitchHalfW + 0.06f)
        goalID = 1;
      if (goalID >= 0) {
        nettingMeshesSrc[goalID].push_back(Vector3(triangleMesh.at(m).vertices[i + 0],
                                                   triangleMesh.at(m).vertices[i + 1],
                                                   triangleMesh.at(m).vertices[i + 2]));
        nettingMeshes[goalID].push_back(&(triangleMesh.at(m).vertices[i]));
      }
    }
  }
}

void Match::UpdateGoalNetting(bool ballTouchesNet) {
  nettingHasChanged = false;
  int sideID = (ball->GetBallGeom()->GetPosition().coords[0] < 0) ? 0 : 1;
  if (ballTouchesNet) {
    // find vertex closest to ball
    float shortestDistance = 100000.0f;
    // int shortestDistanceID = 0;
    for (unsigned int i = 0; i < nettingMeshes[sideID].size(); i++) {
      Vector3 vertex = nettingMeshesSrc[sideID][i];
      float distance = vertex.GetDistance(ball->GetBallGeom()->GetPosition());
      if (distance < shortestDistance) {
        shortestDistance = distance;
        // shortestDistanceID = i;
      }
    }

    // pull vertices towards ball - the closer, the more intense
    for (unsigned int i = 0; i < nettingMeshes[sideID].size(); i++) {
      const Vector3& vertex = nettingMeshesSrc[sideID][i];
      float falloffDistance = 4.0f;
      // float influenceBias = clamp(1.0f - (vertex.GetDistance(ball->GetBallGeom()->GetPosition())
      // - shortestDistance) / falloffDistance, 0.0f, 1.0f);
      float influenceBias =
          pow(clamp((shortestDistance + 0.0001f) /
                        (vertex.GetDistance(ball->GetBallGeom()->GetPosition()) + 0.0001f),
                    0.0f, 1.0f),
              1.5f);
      // net is stuck to woodwork so lay off there
      float woodworkTensionBiasInv = clamp(
          (fabs(ball->GetBallGeom()->GetPosition().coords[0]) - pitchHalfW) * 2.0f, 0.0f, 1.0f);
      influenceBias *= woodworkTensionBiasInv;
      // http://www.wolframalpha.com/input/?i=sin%28x+*+pi+-+0.5+*+pi%29+*+0.5+%2B+0.5+from+x+%3D+0+to+1
      influenceBias = sin(influenceBias * pi - 0.5f * pi) * 0.5f + 0.5f;
      if (influenceBias > 0.0f) {
        Vector3 result =
            vertex * (1.0f - influenceBias) + ball->GetBallGeom()->GetPosition() * influenceBias;
        static_cast<float*>(nettingMeshes[sideID][i])[0] = result.coords[0];
        static_cast<float*>(nettingMeshes[sideID][i])[1] = result.coords[1];
        static_cast<float*>(nettingMeshes[sideID][i])[2] = result.coords[2];
      }
    }
    resetNetting = true;  // make sure to reset next time
    nettingHasChanged = true;

  } else if (resetNetting) {  // ball doesn't touch net (anymore), reset
    for (int sideID = 0; sideID < 2; sideID++) {
      for (unsigned int i = 0; i < nettingMeshes[sideID].size(); i++) {
        static_cast<float*>(nettingMeshes[sideID][i])[0] = nettingMeshesSrc[sideID][i].coords[0];
        static_cast<float*>(nettingMeshes[sideID][i])[1] = nettingMeshesSrc[sideID][i].coords[1];
        static_cast<float*>(nettingMeshes[sideID][i])[2] = nettingMeshesSrc[sideID][i].coords[2];
      }
    }
    resetNetting = false;
    nettingHasChanged = true;
  }
}

void Match::UploadGoalNetting() {
  if (nettingHasChanged) {
    boost::static_pointer_cast<Geometry>(goalsNode->GetObject("goals"))
        ->OnUpdateGeometryData(false);
  }
}

/*
void Match::AddMissingAnim(const MissingAnim &someAnim) {
  bool found = false;
  for (unsigned int i = 0; i < missingAnims.size(); i++) {
    if (someAnim == missingAnims.at(i)) {
      missingAnims.at(i).angleDifference = (missingAnims.at(i).angleDifference *
missingAnims.at(i).timesMissed + someAnim.angleDifference) / (missingAnims.at(i).timesMissed
+ 1.0f); missingAnims.at(i).timesMissed++; found = true; break;
    }
  }
  if (!found) {
    missingAnims.push_back(someAnim);
  }
}
*/
