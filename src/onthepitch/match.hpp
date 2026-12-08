#ifndef _HPP_MATCH
#define _HPP_MATCH

#include <atomic>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>

#include "../data/matchdata.hpp"
#include "../menu/ingame/playerhud.hpp"
#include "../menu/ingame/radar.hpp"
#include "../menu/ingame/scoreboard.hpp"
#include "../menu/ingame/statsoverlay.hpp"
#include "../menu/ingame/tacticsdebug.hpp"
#include "../menu/menutask.hpp"
#include "AIsupport/mentalimage.hpp"
#include "ball.hpp"
#include "base/circular_buffer.hpp"
#include "cameraperspective.hpp"
#include "framework/scheduler.hpp"
#include "officials.hpp"
#include "player/humanoid/animcollection.hpp"
#include "referee.hpp"
#include "scene/objects/audioreceiver.hpp"
#include "scene/objects/camera.hpp"
#include "scene/objects/light.hpp"
#include "scene/objects/sound.hpp"
#include "team.hpp"
#include "types/command.hpp"
#include "types/lockable.hpp"
#include "types/messagequeue.hpp"
#include "utils/gui2/widgets/caption.hpp"

struct ReplaySpatialFrame {
  unsigned long frameTime_ms;
  Vector3 position;
  Quaternion orientation;
};

struct ReplayBallTouchesNetFrame {
  unsigned long frameTime_ms;
  bool ballTouchesNet;
};

struct ReplaySpatial {
  ReplaySpatial(int frameCount) {
    frames = blunted::circular_buffer<ReplaySpatialFrame>(frameCount);
  }
  boost::intrusive_ptr<Spatial> spatial;
  blunted::circular_buffer<ReplaySpatialFrame> frames;
};

struct PlayerBounce {
  Player* opp;
  float force;
};

struct ReplayState {
  ReplayState() { dirty = false; }
  bool dirty;
  unsigned long viewTime_ms;
  int cam;
  float modifierValue;
};

/*
struct MissingAnim {

  MissingAnim() {
    timesMissed = 1;
    angleDifference = 0.0f;
  }

  bool operator == (const MissingAnim &comp) const {
    if (this->outgoingVelocity == comp.outgoingVelocity &&
        this->outgoingDirection.GetDistance(comp.outgoingDirection) < 0.001f &&
        this->outgoingBodyDirection.GetDistance(comp.outgoingBodyDirection) <  0.001f) {
      return true;
    } else {
      return false;
    }
  }

  bool operator < (const MissingAnim &comp) const {
    if (this->timesMissed < comp.timesMissed) return true; else return false;
  }

  Vector3 outgoingDirection;
  e_Velocity outgoingVelocity;
  Vector3 outgoingBodyDirection;
  mutable int timesMissed;
  mutable radian angleDifference;
};
*/

class Match {
public:
  Match(MatchData* matchData, const std::vector<IHIDevice*>& controllers);
  virtual ~Match();

  void Exit();

  void SetRandomSunParams();
  void RandomizeAdboards(boost::intrusive_ptr<Node> stadiumNode);
  void UpdateControllerSetup();
  // Rumbles only the gamepads controlling a team in this match (each pad's
  // own rumble-strength option still applies).
  void RumblePlayingPads(float lowFrequency, float highFrequency, unsigned int duration_ms);

  // Shows or hides the radar and player panels. Overlay pages (pause, replay,
  // half time, full time) hide them so they do not show through or overlap.
  void SetHUDVisible(bool visible);

  void SpamMessage(const std::string& msg, int time_ms = 3000);
  int GetScore(int teamID) { return matchData->GetGoalCount(teamID); }
  Ball* GetBall() { return ball.get(); }
  Team* GetTeam(int teamID) { return teams[teamID].get(); }
  Player* GetPlayer(int playerID);
  void GetAllTeamPlayers(int teamID, std::vector<Player*>& players);
  void GetActiveTeamPlayers(int teamID, std::vector<Player*>& players);
  void GetOfficialPlayers(std::vector<PlayerBase*>& players);

  std::shared_ptr<AnimCollection> GetAnimCollection() { return anims; }

  const MentalImage* GetMentalImage(int history_ms);
  void UpdateLatestMentalImageBallPredictions();

  void ResetSituation(const Vector3& focusPos);

  void Pause(bool doPause) { pause = doPause; }
  bool GetPause() { return pause; }
  void SetMatchPhase(e_MatchPhase newMatchPhase);
  e_MatchPhase GetMatchPhase() const { return matchPhase; }
  // The minute the current period ends at: 45, 90, 105 or 120.
  int PeriodEndMinute() const;
  // Added minutes announced for this period, or -1 before its end.
  int GetAddedMinutes() const { return addedMinutes; }
  // When the referee may end the period: its end plus the added time.
  unsigned long GetPeriodEndTime_ms() const;

  void StartPlay() { inPlay = true; }
  void StopPlay() { inPlay = false; }
  bool IsInPlay() const { return inPlay; }

  void StartSetPiece() { inSetPiece = true; }
  void StopSetPiece() { inSetPiece = false; }
  bool IsInSetPiece() const { return inSetPiece; }
  Referee* GetReferee() { return referee.get(); }
  Officials* GetOfficials() { return officials.get(); }
  const RefereeBuffer& GetRefereeBuffer() { return referee->GetBuffer(); };

  void SetGoalScored(bool onOff) {
    if (onOff == false)
      ballIsInGoal = false;
    goalScored = onOff;
  }
  bool IsGoalScored() const { return goalScored; }
  int GetLastGoalTeamID() const { return lastGoalTeamID; }
  void SetLastTouchTeamID(int id, e_TouchType touchType = e_TouchType_Intentional_Kicked) {
    lastTouchTeamIDs[touchType] = id;
    lastTouchTeamID = id;
    referee->BallTouched();
  }
  int GetLastTouchTeamID(e_TouchType touchType) const { return lastTouchTeamIDs[touchType]; }
  int GetLastTouchTeamID() const { return lastTouchTeamID; }
  Team* GetLastTouchTeam(e_TouchType touchType) {
    if (lastTouchTeamIDs[touchType] != -1)
      return teams[lastTouchTeamIDs[touchType]].get();
    else
      return 0;
  }
  Team* GetLastTouchTeam() {
    if (lastTouchTeamID != -1)
      return teams[lastTouchTeamID].get();
    else
      return teams[0].get();
  }
  Player* GetLastTouchPlayer(e_TouchType touchType) {
    if (GetLastTouchTeam(touchType))
      return GetLastTouchTeam(touchType)->GetLastTouchPlayer(touchType);
    else
      return 0;
  }
  Player* GetLastTouchPlayer() {
    if (GetLastTouchTeam())
      return GetLastTouchTeam()->GetLastTouchPlayer();
    else
      return 0;
  }
  float GetLastTouchBias(int decay_ms, unsigned long time_ms = 0) {
    if (GetLastTouchTeam())
      return GetLastTouchTeam()->GetLastTouchBias(decay_ms, time_ms);
    else
      return 0;
  }
  bool IsBallInGoal() const { return ballIsInGoal; }

  signed int GetBestPossessionTeamID();
  Player* GetDesignatedPossessionPlayer() { return designatedPossessionPlayer; }
  Player* GetBallRetainer() { return ballRetainer; }
  void SetBallRetainer(Player* retainer) { ballRetainer = retainer; }

  float GetAveragePossessionSide(int time_ms) const {
    return possessionSideHistory->GetAverage(time_ms);
  }

  unsigned long GetIterations() const { return iterations.GetData(); }
  unsigned long GetMatchTime_ms() const { return matchTime_ms; }
  unsigned long GetActualTime_ms() const { return actualTime_ms; }

  void GameOver();

  void AddExcitementBoost(float amount, int duration_ms);
  void ToggleStatsOverlay();

  void GetCameraParams(float& zoom, float& height, float& fov, float& angleFactor);
  void SetCameraParams(float zoom, float height, float fov, float angleFactor);

  // Applies the current indicator font size from the configuration to the
  // player-name HUD captions (used by the camera settings page on change).
  void RefreshPlayerHUDIndicatorScale();
  // Applies the current above-player indicator font size to every player's name
  // caption (used by the camera settings page on change).
  void RefreshPlayerIndicatorScale();
  // Re-applies the persisted minimap position/size/orientation to the minimap
  // (used by the camera settings page on change, mid-match).
  void RefreshMinimapSettings();
  // Re-reads the human-player opacity percentage from the configuration (used by
  // the camera settings page on change, mid-match; no restart needed).
  void RefreshHumanPlayerOpacity();
  // Re-reads the player-camera turn-delay and short-turn-reaction settings from
  // the configuration (used by the camera settings page on change, mid-match; no
  // restart needed). They steer the ball-carrier camera facing stabilizer.
  void RefreshPlayerCameraTurnSettings();

  e_CameraPerspective GetCameraPerspective() const { return cameraPerspective; }
  void SetCameraPerspective(e_CameraPerspective perspective) {
    if (perspective == cameraPerspective)
      return;
    cameraPerspective = perspective;
    // Leaving Player mode discards its transition/yaw state; entering it is a
    // fresh activation (the Player branch re-initializes from the target).
    ResetPlayerCamera();
    cameraYawSerial++;  // held Player input references rebase on the change
  }

  // Convert a raw device-space direction (x = screen-right, y = screen-up) into a
  // pitch/world-space direction using the active camera orientation. Identity for
  // Broadcast (preserving its controls exactly); screen-relative for Vertical.
  Vector3 CameraRelativeDirection(const Vector3& deviceDir) const;

  void UpdateIngameCamera();

  // Per-frame: apply the configured opacity to the human-controlled player the
  // Player camera follows, and restore full opacity on anyone else. No-op for
  // other perspectives and when the setting is 100% (alpha 1 keeps the opaque
  // deferred path, so rendering is unchanged).
  void UpdateHumanPlayerOpacity();

  // --- Player (third-person follow) camera ----------------------------------
  // Resolves the locally controlled player (human gamer 0 of teams[0]) fresh
  // every frame. Returns nullptr when nobody is selected or the selection is
  // not an active player; the caller must never cache the pointer.
  Player* GetPlayerCameraTarget();
  // Right-stick deflection (device space, x = screen-right, y = screen-up) of
  // the locally controlled gamer's device; zero for devices without a right
  // stick. Used only by the Player camera's temporary manual override.
  Vector3 GetPlayerCameraRightStick() const;
  // Tag a pending selection change so the Player camera can pick the right
  // transition. Manual (button) switches restart the blend from the current
  // interpolated pose; automatic possession-driven switches only update the
  // destination so repeated auto-switches never freeze the camera mid-blend.
  void NotifyManualPlayerSwitch();
  void NotifyAutoPlayerSwitch();
  // Live camera yaw for the Player mode stable-input reference (Model C).
  Quaternion GetCameraNodeOrientation() const { return cameraNodeOrientation; }
  // Bumped whenever the camera basis is externally invalidated (player switch,
  // perspective change) so per-controller input references can rebase.
  unsigned int GetCameraYawSerial() const { return cameraYawSerial; }
  // Whether the Player camera is currently in ball-carrier mode (the followed
  // locally controlled player carries the ball), using the same debounced
  // CarrierLatch the camera uses to pick its facing target. Only meaningful
  // under the Player perspective; other perspectives never consult it. The
  // movement-input path uses this to gate the stable-input reference (Model C)
  // so a held direction is only frozen while actually carrying the ball.
  bool IsPlayerCamCarrier() const { return playerCamCarrierLatch.carrier; }
  // Full reset (match restart): discard transition, yaw and freeze state.
  void ResetPlayerCamera();

  boost::intrusive_ptr<Camera> GetCamera() { return camera; }
  std::shared_ptr<AnimCollection> GetAnims() { return anims; }

  void Get();
  void Process();
  void PreparePutBuffers();
  void FetchPutBuffers();
  void Put();

  boost::intrusive_ptr<Node> GetDynamicNode();

  void ApplyReplayFrame(unsigned long replayTime_ms);

  void FollowCamera(Quaternion& orientation, Quaternion& nodeOrientation, Vector3& position,
                    float& FOV, const Vector3& targetPosition, float zoom);
  void SetReplayCamera(int camType, const Vector3& target, float modifierValue);

  void SetAutoUpdateIngameCamera(bool autoUpdate = true) {
    if (autoUpdate != autoUpdateIngameCamera) {
      camPos.clear();
      autoUpdateIngameCamera = autoUpdate;
    }
  }

  int GetReplaySize_ms();
  int GetReplayCamCount();

  void ProcessReplayMessages();
  Lockable<ReplayState> replayState;

  MatchData* GetMatchData() { return matchData; }

  float GetMatchDurationFactor() const { return matchDurationFactor; }
  float GetMatchDifficulty() const { return matchDifficulty; }

  std::vector<Vector3>& GetAnimPositionCache(Animation* anim) {
    return animPositionCache.find(anim)->second;
  }

  void UploadGoalNetting();

  unsigned long GetPreviousProcessTime_ms() {
    return previousProcessTime_ms;
  }  // always around 10ms, not a very useful function, probably
  unsigned long GetPreviousPreparePutTime_ms() { return previousPreparePutTime_ms; }
  unsigned long GetPreviousPutTime_ms() { return previousPutTime_ms; }
  int GetTimeSincePreviousProcess_ms() { return timeSincePreviousProcess_ms; }
  int GetTimeSincePreviousPreparePut_ms() { return timeSincePreviousPreparePut_ms; }
  int GetTimeSincePreviousPut_ms() { return timeSincePreviousPut_ms; }

  // void AddMissingAnim(const MissingAnim &someAnim);

  // not sure about how signals work in this game at the moment. whole menu/game thing needs a
  // rethink, i guess
  boost::signals2::signal<void(Match*)> sig_OnMatchPhaseChange;
  boost::signals2::signal<void(Match*)> sig_OnShortReplayMoment;
  boost::signals2::signal<void(Match*)> sig_OnExtendedReplayMoment;
  boost::signals2::signal<void(Match*)> sig_OnGameOver;
  boost::signals2::signal<void(Match*)> sig_OnCreatedMatch;
  boost::signals2::signal<void(Match*)> sig_OnExitedMatch;

protected:
  void GetReplaySpatials(std::list<boost::intrusive_ptr<Spatial>>& spatials);
  void CaptureReplayFrame(unsigned long replayTime_ms);
  bool CheckForGoal(signed int side);

  void CalculateBestPossessionTeamID();
  void UpdateCrowdAudio();
  void CheckHumanoidCollisions();
  void CheckHumanoidCollision(Player* p1, Player* p2, std::vector<PlayerBounce>& p1Bounce,
                              std::vector<PlayerBounce>& p2Bounce);
  void CheckBallCollisions();

  void PrepareGoalNetting();
  void UpdateGoalNetting(bool ballTouchesNet = false);

  // for stuff like animation smoothing, we could need the time elapsed since last Put() and such
  unsigned long previousProcessTime_ms;
  unsigned long previousPreparePutTime_ms;
  unsigned long previousPutTime_ms;
  int timeSincePreviousProcess_ms;
  int timeSincePreviousPreparePut_ms;
  int timeSincePreviousPut_ms;

  MatchData* matchData;
  std::unique_ptr<Team> teams[2];

  std::unique_ptr<Officials> officials;

  boost::intrusive_ptr<Node> dynamicNode;

  boost::intrusive_ptr<Node> cameraNode;
  boost::intrusive_ptr<Camera> camera;
  boost::intrusive_ptr<AudioReceiver> audioReceiver;
  boost::intrusive_ptr<Node> sunNode;

  boost::intrusive_ptr<Node> stadiumNode;
  boost::intrusive_ptr<Node> goalsNode;

  // camera user settings
  float cameraUserZoom;
  float cameraUserHeight;
  float cameraUserFOV;
  float cameraUserAngleFactor;
  e_CameraPerspective cameraPerspective;

  // Human-player opacity setting (percentage 0/25/50/75/100), read from config
  // at match start and refreshed live by RefreshHumanPlayerOpacity. Applied to
  // the followed player's body by UpdateHumanPlayerOpacity.
  int humanPlayerOpacityPercent = _default_HumanPlayerOpacity;

  // Player-camera ball-carrier turn behaviour, read from config at match start
  // and refreshed live by RefreshPlayerCameraTurnSettings. Consumed each frame by
  // the ball-carrier facing stabilizer (playerCamCarrierFacing):
  //   turnDelay_ms     - how long a qualifying (>45 deg) turn stays pending before
  //                      the camera accepts it (0 = accept immediately).
  //   shortTurnImmediate - whether sub-threshold (<45 deg) turns are accepted
  //                      immediately rather than ignored.
  int playerCamTurnDelay_ms = _default_PlayerCameraTurnDelay;
  bool playerCamShortTurnImmediate = _default_PlayerCameraShortTurnReaction != 0;

  std::shared_ptr<AnimCollection> anims;

  const std::vector<IHIDevice*>& controllers;

  std::unique_ptr<Ball> ball;

  std::vector<std::shared_ptr<MentalImage>>
      mentalImages;  // [index] == index * 10 ms ago ([0] == now)

  std::unique_ptr<Gui2ScoreBoard> scoreboard;
  std::unique_ptr<Gui2PlayerHUD> playerHUD;
  std::unique_ptr<Gui2Radar> radar;
  std::unique_ptr<Gui2TacticsDebug> tacticsDebug;
  std::unique_ptr<Gui2Caption> messageCaption;
  std::unique_ptr<Gui2StatsOverlay> statsOverlay;
  unsigned long messageCaptionRemoveTime_ms;

  // HUD changes asked for on the game thread (Process, menu events) and
  // applied in Put on the graphics thread, so each widget is only drawn from
  // one thread. Drawing the same caption from both corrupted the heap.
  std::mutex hudRequestMutex;
  std::string pendingMessage;
  int pendingMessageTime_ms = 0;
  bool hasPendingMessage = false;
  bool pendingStatsToggle = false;

  mutable Lockable<unsigned long> iterations;
  TaskSequenceInfo gameSequenceInfo;
  unsigned long matchTime_ms;
  double matchTimeExact_ms;
  unsigned long actualTime_ms;
  unsigned long buf_matchTime_ms;
  unsigned long buf_actualTime_ms;
  unsigned long fetchedbuf_matchTime_ms;
  unsigned long fetchedbuf_actualTime_ms;
  unsigned long goalScoredTimer;

  bool pause;
  e_MatchPhase matchPhase;  // 0 - first half; 1 - second half; 2 - 1st extra time; 3 - 2nd extra
                            // time; 4 - penalties
  bool inPlay;
  bool inSetPiece;
  bool goalScored;  // true after goal scored, false again after next match state change
  bool ballIsInGoal;
  int lastGoalTeamID;
  Player* lastGoalScorer;
  int lastTouchTeamIDs[e_TouchType_SIZE];
  int lastTouchTeamID;
  signed int bestPossessionTeamID;
  Player* designatedPossessionPlayer;
  Player* ballRetainer;

  bool gameOver;
  // Stoppage time for the current period: goals and cards so far, and the
  // added minutes once announced (-1 until the period reaches its end).
  int periodGoals = 0;
  int periodStartCards = 0;
  // Atomic: Put reads it on the graphics thread for the scoreboard.
  std::atomic<int> addedMinutes{-1};
  int TotalCards() const;
  bool gameOverSignalled = false;

  boost::intrusive_ptr<Node> fullbodyNode;
  std::map<Vector3, Vector3> colorCoords;

  std::unique_ptr<ValueHistory<float>> possessionSideHistory;

  bool autoUpdateIngameCamera;

  // camera
  Quaternion cameraOrientation;
  Quaternion cameraNodeOrientation;
  Vector3 cameraNodePosition;
  float cameraFOV;
  float cameraNearCap;
  float cameraFarCap;

  // Player (third-person follow) camera state. Yaw and pitch are kept as
  // explicit scalars so a future temporary user offset can be added without
  // restructuring. All of this is only meaningful in e_CameraPerspective_Player.
  bool playerCamInitialized = false;  // false => next frame is a fresh activation (snap)
  radian playerCamYaw = 0.0f;         // currently RENDERED rig yaw (what the camera uses)
  radian playerCamPitch = 0.0f;       // current smoothed elevation (angle from vertical)
  Vector3 playerCamPosition;          // current smoothed rig position
  float playerCamFOV = 40.0f;
  bool playerCamBlending = false;            // an active transition to a (re)targeted pose
  unsigned long playerCamBlendStart_ms = 0;  // match-clock time the transition began
  Vector3 playerCamBlendFromPos;
  radian playerCamBlendFromYaw = 0.0f;
  radian playerCamBlendFromPitch = 0.0f;
  bool playerCamPendingManualSwitch = false;
  bool playerCamPendingAutoSwitch = false;
  // Camera-facing policy state (two modes: ball-tracking / ball-carrier).
  // playerCamYaw is the RENDERED rig yaw; the target the modes produce is never
  // applied directly -- the yaw eases toward it so the view never snaps.
  blunted::CarrierFacingStabilizer playerCamCarrierFacing;  // ball-carrier countdown
  blunted::CarrierLatch playerCamCarrierLatch;  // debounced "controlled player carries the ball"
  bool playerCamHaveBallYaw = false;            // do we hold a valid ball-relative yaw yet?
  radian playerCamBallYaw = 0.0f;  // last valid ball-relative target yaw (retained when degenerate)
  // Temporary right-stick camera override (Player perspective only). Stores
  // only its own offsets, layered on top of the LIVE baseline pose each frame,
  // so the tracking/carrier/look-ahead baseline keeps moving underneath and
  // releasing the stick decays back onto the current baseline, never a stale
  // snapshot.
  blunted::PlayerCamStickOverride playerCamStickOverride;
  e_CameraPerspective playerCamPrevPerspective = e_CameraPerspective_Player;
  unsigned long playerCamLastUpdate_ms = 0;  // last camera-update match-clock time
  unsigned int cameraYawSerial = 0;          // bumped on switch / perspective change

  TemporalSmoother<Quaternion> buf_cameraOrientation;
  TemporalSmoother<Quaternion> buf_cameraNodeOrientation;
  TemporalSmoother<Vector3> buf_cameraNodePosition;
  TemporalSmoother<float> buf_cameraFOV;
  float buf_cameraNearCap;
  float buf_cameraFarCap;
  Quaternion fetchedbuf_cameraOrientation;
  Quaternion fetchedbuf_cameraNodeOrientation;
  Vector3 fetchedbuf_cameraNodePosition;
  float fetchedbuf_cameraFOV;
  float fetchedbuf_cameraNearCap;
  float fetchedbuf_cameraFarCap;

  int fetchedbuf_timeDelta;

  unsigned int lastBodyBallCollisionTime_ms;

  std::deque<Vector3> camPos;  // todo: circular buffer?

  std::unique_ptr<Referee> referee;

  std::shared_ptr<MenuTask> menuTask;

  std::shared_ptr<Scene3D> scene3D;

  boost::intrusive_ptr<Sound> crowd01;
  boost::intrusive_ptr<Sound> crowd02;

  std::vector<std::unique_ptr<ReplaySpatial>> replay;
  blunted::circular_buffer<ReplayBallTouchesNetFrame> replayBallTouchesNetFrames;
  bool resetNetting;
  bool nettingHasChanged;

  float excitement;
  float excitementEventBoost;
  int excitementEventTimer_ms;
  float crowdAmbientGain;
  float crowdReactionGain;

  Vector3 previousBallPos;

  float matchDurationMinutes;
  float matchDurationFactor;
  float matchTimeScale;

  std::map<Animation*, std::vector<Vector3>> animPositionCache;

  std::vector<Vector3> nettingMeshesSrc[2];
  std::vector<float*> nettingMeshes[2];

  // boost::intrusive_ptr<Light> lightTest[100];

  // todo: this is temporary
  bool _positionLogging;
  std::ofstream positionLogFile;

  // std::vector<MissingAnim> missingAnims;

  float matchDifficulty;
};

#endif
