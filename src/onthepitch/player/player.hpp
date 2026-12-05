#ifndef _HPP_PLAYER
#define _HPP_PLAYER

#include "../../menu/menutask.hpp"
#include "humanoid/humanoid.hpp"
#include "playerbase.hpp"
#include "utils/gui2/widgets/caption.hpp"

class Match;
class Team;
class ElizaController;

struct TacticalPlayerSituation {
  float forwardSpaceRating;
  float toGoalSpaceRating;
  float spaceRating;
  float forwardRating;
};

class Player : public PlayerBase {
public:
  Player(Team* team, PlayerData* playerData);
  virtual ~Player();

  Humanoid* CastHumanoid();
  ElizaController* CastController();

  int GetTeamID() const;
  Team* GetTeam();

  // get ready for some action
  virtual void Activate(boost::intrusive_ptr<Node> humanoidSourceNode,
                        boost::intrusive_ptr<Node> fullbodySourceNode,
                        std::map<Vector3, Vector3>& colorCoords,
                        boost::intrusive_ptr<Resource<Surface>> kit,
                        std::shared_ptr<AnimCollection> animCollection);
  // go back to bench/take a shower
  virtual void Deactivate();

  bool TouchPending() { return CastHumanoid()->TouchPending(); }
  bool TouchAnim() { return CastHumanoid()->TouchAnim(); }
  Vector3 GetTouchPos() { return CastHumanoid()->GetTouchPos(); }
  int GetTouchFrame() { return CastHumanoid()->GetTouchFrame(); }
  int GetCurrentFrame() { return CastHumanoid()->GetCurrentFrame(); }

  void SelectRetainAnim() { CastHumanoid()->SelectRetainAnim(); }

  inline e_FunctionType GetCurrentFunctionType() {
    return CastHumanoid()->GetCurrentFunctionType();
  }
  FormationEntry GetFormationEntry();
  inline void SetDynamicFormationEntry(FormationEntry entry) { dynamicFormationEntry = entry; }
  inline FormationEntry GetDynamicFormationEntry() { return dynamicFormationEntry; }
  inline void SetManMarkingID(int id) { manMarkingID = id; }
  inline int GetManMarkingID() { return manMarkingID; }

  bool HasPossession() const;
  bool HasBestPossession() const;
  bool HasUniquePossession() const;
  inline int GetPossessionDuration_ms() const { return possessionDuration_ms; }
  inline int GetTimeNeededToGetToBall_ms() const { return timeNeededToGetToBall_ms; }
  inline int GetTimeNeededToGetToBall_optimistic_ms() const {
    return timeNeededToGetToBall_optimistic_ms;
  }
  inline int GetTimeNeededToGetToBall_previous_ms() const {
    return timeNeededToGetToBall_previous_ms;
  }
  void SetDesiredTimeToBall_ms(int ms) { desiredTimeToBall_ms = ms; }
  int GetDesiredTimeToBall_ms() const {
    return std::clamp(desiredTimeToBall_ms, static_cast<int>(timeNeededToGetToBall_ms), 1000000);
  }
  bool AllowLastDitch(bool includingPossessionAmount = true) const;

  void TriggerControlledBallCollision() { triggerControlledBallCollision = true; }
  bool IsControlledBallCollisionTriggered() { return triggerControlledBallCollision; }
  void ResetControlledBallCollisionTrigger() { triggerControlledBallCollision = false; }

  float GetAverageVelocity(float timePeriod_sec);  // is reset on ResetSituation() calls

  void UpdatePossessionStats(bool onInterval = true);

  float GetClosestOpponentDistance() const;

  const TacticalPlayerSituation& GetTacticalSituation() { return tacticalSituation; }

  virtual void Process();
  virtual void PreparePutBuffers(unsigned long snapshotTime_ms);
  virtual void FetchPutBuffers(unsigned long putTime_ms);
  void Put2D();
  void Hide2D();

  // Reads the Player Indicator Font Size from the configuration and resizes the
  // above-player name caption accordingly. 100% preserves the original size.
  void ApplyIndicatorFontSize();
  // The scale the above-player caption should currently use (snapped to one of
  // the five supported steps). Lets Put2D detect a live config change cheaply.
  float IndicatorFontTargetScale() const;

  // Whether this player currently has an above-player name indicator rendered on
  // the pitch. This is the single source of truth for that visibility: it is the
  // exact condition Player::PreparePutBuffers uses to drive the caption (and the
  // one Player::Put2D draws from), so the minimap and any other consumer can reuse
  // it instead of re-deriving the rule. A player is highlighted when a human gamer
  // currently controls it, or -- on a team with no human gamers (a CPU side) -- when
  // it is that team's designated possession player. In AI-debug mode every player is
  // highlighted (matching the constructor's always-on caption).
  bool IsNameIndicatorActive() const;

  // The graphics-thread-safe view of the above-player indicator: the double-buffered
  // value that Player::Put2D actually renders the caption from this frame. The live
  // IsNameIndicatorActive() reads game-thread state (human-gamer selection, the
  // designated possession player) and must not be touched from the graphics thread;
  // this accessor returns the snapshot published by FetchPutBuffers, so the minimap
  // -- which draws on the graphics thread inside Match::Put -- can highlight exactly
  // the players whose name captions are rendered, without a data race.
  bool IsNameIndicatorShown() const { return fetchedbuf_nameCaptionShowCondition; }

  // Whether this player is a CPU-controlled *active* player: one whose above-player
  // name indicator is driven by the CPU side's designated possession player rather
  // than by a human gamer's selection. This is the CPU opponent's "selected" player
  // that the minimap's "On, except CPU" mode suppresses. It reuses the same
  // game-state predicates as IsNameIndicatorActive(), split out so the two can be
  // told apart without re-deriving active-player status.
  bool IsHumanControlledActive() const;

  // The graphics-thread-safe snapshot of IsHumanControlledActive(), published by
  // FetchPutBuffers alongside IsNameIndicatorShown(). The minimap draws on the
  // graphics thread and must not read live selection/possession state, so the CPU
  // distinction is double-buffered exactly like the indicator visibility.
  bool IsHumanControlledActiveShown() const {
    return fetchedbuf_humanControlledActiveCondition;
  }

  void GiveYellowCard(unsigned long giveTime_ms) {
    cards++;
    cardEffectiveTime_ms = giveTime_ms;
  }
  void GiveRedCard(unsigned long giveTime_ms) {
    cards += 3;
    cardEffectiveTime_ms = giveTime_ms;
  }
  int GetCards() const { return cards; }

  void SendOff();

  float GetStaminaStat() const;
  virtual float GetStat(const char* name) const;

  virtual void ResetSituation(const Vector3& focusPos);

protected:
  void _CalculateTacticalSituation();

  Team* team;

  signed int manMarkingID;

  FormationEntry dynamicFormationEntry;

  bool hasPossession;
  bool hasBestPossession;
  bool hasUniquePossession;
  int possessionDuration_ms;
  unsigned int timeNeededToGetToBall_ms;
  unsigned int timeNeededToGetToBall_optimistic_ms;
  unsigned int timeNeededToGetToBall_previous_ms;

  bool triggerControlledBallCollision;

  TacticalPlayerSituation tacticalSituation;

  bool buf_nameCaptionShowCondition;
  bool buf_debugCaptionShowCondition;
  bool buf_humanControlledActiveCondition;
  std::string buf_nameCaption;
  std::string buf_debugCaption;
  Vector3 buf_nameCaptionPos;
  Vector3 buf_debugCaptionPos;
  Vector3 buf_playerColor;
  Vector3 buf_debugCaptionColor;

  bool fetchedbuf_nameCaptionShowCondition;
  bool fetchedbuf_debugCaptionShowCondition;
  bool fetchedbuf_humanControlledActiveCondition;
  std::string fetchedbuf_nameCaption;
  std::string fetchedbuf_debugCaption;
  Vector3 fetchedbuf_nameCaptionPos;
  Vector3 fetchedbuf_debugCaptionPos;
  Vector3 fetchedbuf_playerColor;
  Vector3 fetchedbuf_debugCaptionColor;

  Gui2Caption* nameCaption;
  Gui2Caption* debugCaption;

  float indicatorScale;

  std::shared_ptr<MenuTask> menuTask;

  int desiredTimeToBall_ms;
  Vector3 idealMovement;

  int cards;  // 1 == 1 yellow; 2 == 2 yellow; 3 == 1 red; 4 == 1 yellow, 1 red

  unsigned long cardEffectiveTime_ms;
};

#endif
