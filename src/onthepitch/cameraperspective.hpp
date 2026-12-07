#ifndef _HPP_ONTHEPITCH_CAMERAPERSPECTIVE
#define _HPP_ONTHEPITCH_CAMERAPERSPECTIVE

#include <cmath>

#include "base/math/quaternion.hpp"
#include "base/math/vector3.hpp"

namespace blunted {

// Gameplay camera perspectives. Broadcast is the historical side-on view and
// the default; Vertical looks along the pitch length (one goal at the top of
// the screen, the other at the bottom); Player is a third-person follow camera
// locked behind the locally controlled player.
enum e_CameraPerspective {
  e_CameraPerspective_Broadcast = 0,
  e_CameraPerspective_Vertical = 1,
  e_CameraPerspective_Player = 2
};

const int _default_CameraPerspective = e_CameraPerspective_Broadcast;

// Rotate a device-space direction (x = screen-right, y = screen-up) into
// pitch/world space using the gameplay camera's yaw-only orientation
// (cameraNodeOrientation). The camera rig's local +Y is its forward and local
// +X its right, so rotating those basis vectors by the camera yaw and
// recombining them with the input yields a screen-relative world direction.
//
// This is a pure 2D rotation: it preserves vector magnitude, so analog stick
// magnitude, radial dead zones and diagonal normalization (all of which are
// computed on the device vector before this runs) are unaffected. The z
// component of the rotated basis vectors is discarded, keeping movement in the
// pitch plane.
inline Vector3 CameraRelativeDirection(const Vector3& deviceDir,
                                        const Quaternion& cameraNodeOrientation) {
  Vector3 forward = cameraNodeOrientation * Vector3(0, 1, 0);
  forward.coords[2] = 0;
  forward.Normalize();
  Vector3 right = cameraNodeOrientation * Vector3(1, 0, 0);
  right.coords[2] = 0;
  right.Normalize();
  return forward * deviceDir.coords[1] + right * deviceDir.coords[0];
}

// Missing, malformed or unrecognized stored values fall back to Broadcast so
// that existing users and corrupt configurations behave exactly as before.
inline e_CameraPerspective SanitizeCameraPerspective(int value) {
  if (value == e_CameraPerspective_Vertical)
    return e_CameraPerspective_Vertical;
  if (value == e_CameraPerspective_Player)
    return e_CameraPerspective_Player;
  return e_CameraPerspective_Broadcast;
}

// --- human-player opacity (Player camera) -----------------------------------

// Default reproduces the historical fully-opaque appearance, so the setting is
// inert unless the user opts in.
const int _default_HumanPlayerOpacity = 100;

// Stable configuration key for the human-player opacity percentage.
inline const char* const kHumanPlayerOpacityKey = "human_player_opacity";

// The setting is a discrete five-step pulldown (0/25/50/75/100 %). Any other
// stored value (missing, corrupt, or a stale continuous value) falls back to
// fully opaque so existing configurations are never altered.
inline int SanitizeHumanPlayerOpacity(int value) {
  switch (value) {
    case 0:
    case 25:
    case 50:
    case 75:
    case 100:
      return value;
    default:
      return _default_HumanPlayerOpacity;
  }
}

// Resolve the render alpha for a player body from the active camera
// perspective, whether that player is the one the Player camera follows, and
// the configured opacity percentage.
//
// The transparency is deliberately restricted to the single human-controlled
// player the Player camera is following: every other player, and the followed
// player under Broadcast/Vertical, stays fully opaque (alpha 1). The percentage
// is sanitized so a corrupt stored value can never make the followed player
// vanish or misbehave. At 100% this returns exactly 1 so the opaque render path
// is used and rendering is identical to the pre-feature behaviour.
inline float ResolveHumanPlayerOpacityAlpha(e_CameraPerspective perspective,
                                            bool isPlayerCameraTarget, int opacityPercent) {
  if (perspective != e_CameraPerspective_Player) return 1.0f;
  if (!isPlayerCameraTarget) return 1.0f;
  int percent = SanitizeHumanPlayerOpacity(opacityPercent);
  return static_cast<float>(percent) / 100.0f;
}

// --- Player camera math -----------------------------------------------------
// The gameplay camera rig's local +Y is its forward and it yaws about world +Z,
// so a yaw of `a` aims the forward at (-sin a, cos a). To look along a unit
// world facing (fx, fy) we therefore need cos a = fy and sin a = -fx:
//
//   yaw = atan2(-fx, fy)   (returns directly in (-pi, pi])
//
// which is verified against Quaternion::SetAngleAxis and the cardinal tests.

// Facing world vector -> camera rig yaw that looks along it.
inline radian PlayerCameraYaw(const Vector3& facing) {
  return std::atan2(-facing.coords[0], facing.coords[1]);
}

// Shortest signed arc from `from` to `to`, in (-pi, pi]. Sign follows from - to
// (the direction you must turn FROM `from` to reach `to` the short way).
inline radian ShortestArc(radian from, radian to) {
  return ModulateIntoRange(-pi, pi, from - to);
}

// Shortest-arc interpolation between two yaws (t in [0,1]).
inline radian LerpAngle(radian from, radian to, float t) {
  return from - ShortestArc(from, to) * t;
}

// --- slider mappings --------------------------------------------------------
// Each maps a normalized slider (0..1) to a physical quantity. Zoom is stored
// as a DISTANCE so a higher slider means closer (smaller distance).

// Zoom: 22 m (far) down to 2 m (close).
inline float PlayerCameraDistance(float zoom) {
  return 22.0f - zoom * 20.0f;
}

// Height: 0.6 .. 15 m above the focus.
inline float PlayerCameraElevation(float height) {
  return 0.6f + height * 14.4f;
}

// Vertical field of view: 40 .. 90 degrees.
inline float PlayerCameraFOV(float fov) {
  return 40.0f + fov * 50.0f;
}

// Aim: constant look-ahead distance along the body facing, 0 .. 8 m.
inline float PlayerCameraLookAhead(float angleFactor) {
  return angleFactor * 8.0f;
}

// --- camera-facing policy (ball-tracking / ball-carrier) --------------------

// Exponentially ease `current` toward `target` along the shortest arc. The blend
// fraction `1 - exp(-dt / tau)` depends only on elapsed time, so the motion is
// frame-rate independent and never overshoots. A larger `tau` turns more slowly
// and deliberately; `tau <= 0` snaps immediately.
inline radian ApproachYaw(radian current, radian target, float dtSec, float tauSec) {
  if (tauSec <= 0.0f) return target;
  if (dtSec <= 0.0f) return current;
  float blend = 1.0f - std::exp(-dtSec / tauSec);
  return current - ShortestArc(current, target) * blend;
}

// Horizontal yaw that faces from `focusPos` toward `ballPos`, using the same
// yaw convention as PlayerCameraYaw (the camera's forward aims at the ball).
// Returns false for degenerate geometry (ball nearly coincident with the focus,
// or a near-zero horizontal separation) so the caller can retain its last valid
// yaw instead of producing an unstable orientation.
inline bool PlayerCameraBallYaw(const Vector3& focusPos, const Vector3& ballPos,
                                radian& outYaw) {
  Vector3 dir = ballPos - focusPos;
  dir.coords[2] = 0;
  if (dir.GetLength() < 0.25f) return false;
  outYaw = PlayerCameraYaw(dir);
  return true;
}

// Unit direction the Player-camera look-ahead should offset along.
//
// When the controlled player is NOT carrying the ball the look-ahead points from
// the player TOWARD THE BALL, so a high camera keeps the ball and the play in
// view even while the player retreats or faces away. The player's movement and
// body-facing are deliberately ignored here. When the player IS carrying the ball
// the ball is too close to give a useful direction, so we fall back to the
// existing body-facing behaviour. Also falls back to body-facing for degenerate
// geometry (ball coincident with the player, or a near-zero horizontal
// separation), reusing the same threshold as PlayerCameraBallYaw.
//
// Returns false when it fell back to body-facing (degenerate ball separation) so
// callers can tell the two cases apart if needed.
inline bool PlayerCameraLookAheadDirection(const Vector3& focusPos,
                                           const Vector3& ballPos,
                                           const Vector3& bodyFacing,
                                           bool carryingBall,
                                           Vector3& outDir) {
  if (carryingBall) {
    outDir = bodyFacing;
    return false;
  }
  Vector3 toBall = ballPos - focusPos;
  toBall.coords[2] = 0;
  float len = toBall.GetLength();
  if (len < 0.25f) {
    outDir = bodyFacing;  // degenerate: keep the previous body-facing look
    return false;
  }
  outDir = toBall * (1.0f / len);
  return true;
}

// Full carrier look-ahead computation, the single source of truth shared by the
// camera (match.cpp) and the tests.
//
// When the controlled player is NOT carrying the ball the look-ahead points from
// the player TOWARD THE BALL, so a high camera keeps the ball and the play in
// view even while the player retreats or faces away. The player's movement and
// body-facing are deliberately ignored here (bodyFacing is only the degenerate-
// geometry fallback). When the player IS carrying the ball the ball is too close
// to give a useful direction, so look-ahead follows the carrier's STABILIZED
// heading (stabilizedHeadingYaw, the same committed direction the delayed
// camera-turn logic holds) rather than the instantaneous body-facing. This keeps
// the AIM POINT from swinging during a large turn while the camera deliberately
// holds its previous side: because the camera position is derived from that same
// locked heading, the camera-to-target geometry (and so the camera pitch) stays
// constant for the whole countdown, then moves together with the camera once the
// turn is accepted.
//
// lookAheadDist comes straight from the Aim slider (PlayerCameraLookAhead).
struct PlayerCameraLook {
  Vector3 dir;     // unit look direction
  Vector3 target;  // focus + dir * lookAheadDist (the camera-pitch aim point)
};

inline PlayerCameraLook PlayerCameraLookAheadTarget(const Vector3& focusPos,
                                                    const Vector3& ballPos,
                                                    const Vector3& bodyFacing,
                                                    bool carryingBall,
                                                    radian carrierStabilizedYaw,
                                                    radian nonCarrierFacingYaw,
                                                    float lookAheadDist) {
  // The single heading-selection decision, shared by the camera and the tests:
  // a carrier aims along the stabilized (committed) heading so the aim point does
  // not swing during a delayed turn; a non-carrier falls back to the live
  // body-facing (used only when the ball geometry is degenerate, since the
  // ball-relative path below otherwise ignores facing).
  radian headingYaw = carryingBall ? carrierStabilizedYaw : nonCarrierFacingYaw;
  Vector3 heading(-std::sin(headingYaw), std::cos(headingYaw), 0);
  PlayerCameraLook out;
  PlayerCameraLookAheadDirection(focusPos, ballPos, heading, carryingBall, out.dir);
  out.target = focusPos + out.dir * lookAheadDist;
  return out;
}

// Facing-change threshold that (re)starts the ball-carrier stability countdown.
// Smaller body-facing wobble leaves the countdown running.
const radian kPlayerCamFacingStabilityAngle = 0.25f * pi;  // 45 degrees

// Length of the ball-carrier stability countdown: the camera keeps facing its
// previous direction this long after a significant turn before committing to
// the player's exact current facing. This is the DEFAULT delay; the user can
// select a shorter one (or turn the delay off entirely) via the
// "Player camera turn delay" setting (see kPlayerCamTurnDelay* below).
const unsigned long kPlayerCamStability_ms = 1000;

// --- player camera turn-behaviour settings ----------------------------------

// "Player camera turn delay": how long a qualifying large (>45 degree) turn must
// stay pending before the camera accepts it. Off (0) accepts such a turn on the
// frame it is detected; 500 and 1000 require the turn to remain pending that long.
// The default reproduces the historical one-second countdown.
const int _default_PlayerCameraTurnDelay = 1000;

// "Player camera short turn reaction": whether turns BELOW the 45-degree
// threshold are accepted immediately (On) or leave the committed camera heading
// unchanged (Off, the historical behaviour). This only ever affects sub-threshold
// turns; large turns always follow the turn-delay setting.
const int _default_PlayerCameraShortTurnReaction = 0;  // Off

// Stable configuration keys (snake_case, like every other persisted setting).
inline const char* const kPlayerCamTurnDelayKey = "player_camera_turn_delay";
inline const char* const kPlayerCamShortTurnReactionKey = "player_camera_short_turn_reaction";

// The supported discrete turn delays, in milliseconds. 0 means "Off" (immediate
// acceptance of a qualifying large turn).
inline const int* PlayerCamTurnDelays() {
  static const int kDelays[3] = {0, 500, 1000};
  return kDelays;
}
inline const int kPlayerCamTurnDelayCount = 3;

// Snaps a stored delay to the nearest supported value so an arbitrary or corrupt
// stored value stays usable. Missing values fall back to the historical 1 second.
inline int SanitizePlayerCamTurnDelay(int delay_ms) {
  int best = PlayerCamTurnDelays()[0];
  int bestDistance = std::abs(delay_ms - best);
  for (int i = 1; i < kPlayerCamTurnDelayCount; i++) {
    const int distance = std::abs(delay_ms - PlayerCamTurnDelays()[i]);
    if (distance < bestDistance) {
      best = PlayerCamTurnDelays()[i];
      bestDistance = distance;
    }
  }
  return best;
}

// Stored short-turn reaction is a 0/1 flag. Any other stored value (missing,
// corrupt, or a stale non-binary value) falls back to Off so existing
// configurations keep the historical sub-threshold behaviour.
inline int SanitizePlayerCamShortTurnReaction(int value) {
  if (value == 1) return 1;
  return 0;
}

// Ball-carrier facing stabilizer.
//
// When the controlled player carries the ball the camera follows their BODY
// facing, but deliberately delayed: a significant (>45 degree) turn away from
// the committed direction opens a one-second countdown, and only when it
// expires does the camera accept the player's EXACT current facing as its new
// target. This lets the camera hold still while the player turns to read the
// pitch, and never executes an obsolete pending direction:
//   - only ONE countdown exists; a newer significant turn REPLACES it (by
//     re-anchoring the reference and restarting the full second), so rapid
//     turns never queue stale targets;
//   - small wobble (<45 degrees from the countdown's reference) never restarts
//     the timer, so animation noise cannot keep it from ever expiring;
//   - at expiry the CURRENT facing is read, so smaller adjustments made during
//     the countdown are honored rather than the direction that started it.
struct CarrierFacingStabilizer {
  bool counting = false;
  radian acceptedYaw = 0.0f;   // direction the camera is committed to (its target)
  radian referenceYaw = 0.0f;  // facing captured when the current countdown began
  unsigned long countdownStart_ms = 0;

  // (Re)initialize without a pending countdown, adopting `initialFacing` as the
  // committed direction. Used on mode entry / player switch so a stale countdown
  // can never fire.
  void Reset(radian initialFacing) {
    counting = false;
    acceptedYaw = initialFacing;
    referenceYaw = initialFacing;
    countdownStart_ms = 0;
  }

  // Advance the countdown. `facing` is the player's exact current body-facing
  // yaw; `now_ms` is the monotonic match-clock time in milliseconds.
  //
  // `delay_ms` is the configured large-turn delay (one of PlayerCamTurnDelays()):
  // how long a qualifying (>45 degree) turn must stay pending before it is
  // accepted. 0 means a qualifying turn is accepted on the frame it is detected.
  // `shortTurnImmediate` enables immediate acceptance of sub-threshold (<45
  // degree) turns; when false (the default) such turns leave the committed
  // heading unchanged. Large turns ALWAYS follow `delay_ms` regardless of
  // `shortTurnImmediate`.
  //
  // The defaults reproduce the historical behaviour (1-second large-turn delay,
  // sub-threshold turns ignored).
  void Update(radian facing, unsigned long now_ms,
              unsigned long delay_ms = kPlayerCamStability_ms,
              bool shortTurnImmediate = false) {
    if (!counting) {
      // Idle: classify the turn away from the committed direction.
      if (std::fabs(ShortestArc(facing, acceptedYaw)) > kPlayerCamFacingStabilityAngle) {
        // Large turn: accept immediately, or open a countdown of delay_ms.
        if (delay_ms == 0) {
          Accept(facing);
        } else {
          counting = true;
          referenceYaw = facing;
          countdownStart_ms = now_ms;
        }
      } else if (shortTurnImmediate) {
        // Sub-threshold turn, immediate reaction enabled: accept right away.
        Accept(facing);
      }
      return;
    }
    // Counting down: a newer significant turn (measured from THIS countdown's
    // reference) supersedes the pending one and restarts the full delay.
    if (std::fabs(ShortestArc(facing, referenceYaw)) > kPlayerCamFacingStabilityAngle) {
      referenceYaw = facing;
      countdownStart_ms = now_ms;
    } else if ((now_ms - countdownStart_ms) >= delay_ms) {
      // Countdown survived: commit to the exact current facing.
      Accept(facing);
    }
    // else: a small adjustment — leave the timer running, do not restart.
  }

 private:
  // Commit to `facing` as the accepted heading and clear any pending countdown.
  // Both the camera target and the look-ahead read `acceptedYaw`, so a single
  // acceptance keeps the two coherent.
  void Accept(radian facing) {
    acceptedYaw = facing;
    referenceYaw = facing;
    counting = false;
  }
};

// Grace period (ms) the ball-carrier mode stays engaged after the possession
// flag drops. Ordinary dribbling is a sequence of discrete touches during which
// the per-frame possession signal can momentarily dip (the ball is briefly
// nudged ahead and re-controlled); this grace bridges those dips so the camera
// does not flicker back to ball-tracking mid-carry. A GENUINE loss (player no
// longer near/in control of the ball) outlasts the grace and releases.
const unsigned long kPlayerCamCarrierGrace_ms = 300;

// Decides whether the controlled player is the ACTUAL ball carrier and, from
// that, which camera-facing target to use this frame.
//
// Possession source: the per-player `hasPossession` flag (Player::HasPossession,
// refreshed every frame from AI_HasPossession). This stays engaged throughout
// ordinary carrying/dribbling. We deliberately do NOT use GetBallRetainer(),
// which is only held while the ball is superglued to a body part during a
// retain-state animation and is cleared between dribble touches -- using it made
// `carrier` flicker false during normal carrying and silently drop the camera
// back into ball-tracking.
//
// The short loss-grace debounces momentary possession dips so a stable carry is
// never interrupted, while a genuine loss (flag stays false past the grace)
// reliably returns the camera to ball-tracking.
struct CarrierLatch {
  bool carrier = false;              // debounced "controlled player is the carrier"
  bool rawPossession = false;        // most recent raw possession input
  unsigned long lastPossession_ms = 0;

  void Reset() {
    carrier = false;
    rawPossession = false;
    lastPossession_ms = 0;
  }

  // Advance the latch. `possession` is the controlled player's per-frame
  // HasPossession(); `now_ms` is the monotonic match-clock time in ms.
  // Returns true when the camera should be in ball-carrier mode.
  bool Update(bool possession, unsigned long now_ms) {
    rawPossession = possession;
    if (possession) {
      carrier = true;
      lastPossession_ms = now_ms;
    } else if (carrier && (now_ms - lastPossession_ms) >= kPlayerCamCarrierGrace_ms) {
      carrier = false;  // genuine loss: outlasted the grace
    }
    return carrier;
  }
};

// --- temporary right-stick camera override (Player perspective only) --------

// Full right/left stick deflection maps to this much temporary yaw offset.
const radian kPlayerCamStickMaxYaw = 0.5f * pi;  // +/-90 degrees

// Full up deflection raises the camera this far above its live baseline height.
const float kPlayerCamStickMaxRaise = 5.0f;

// Full down deflection lowers the camera toward this absolute floor (the same
// minimum the Height slider bottoms out at), never below it.
const float kPlayerCamStickMinHeight = 0.6f;

// Time constant for easing the temporary offsets back to zero once the stick is
// released. Held deflection tracks the stick directly; only the release is
// smoothed, so the override feels immediate while held and settles on let-go.
const float kPlayerCamStickReturnSec = 0.15f;

// Temporary yaw offset for a right-stick horizontal deflection (device x,
// screen-right positive). Positive yaw turns the rig's forward (-sin, cos)
// toward screen-LEFT, so a RIGHT push must SUBTRACT yaw: full right -> -90
// degrees (look right), full left -> +90 degrees (look left).
inline radian PlayerCamStickYawOffset(float deviceX) {
  return std::clamp(deviceX, -1.0f, 1.0f) * -kPlayerCamStickMaxYaw;
}

// Temporary height offset (metres, added to the live baseline camera height)
// for a right-stick vertical deflection (device y, screen-up positive). Up is
// bounded by kPlayerCamStickMaxRaise; down is clamped to the lowest reachable
// height at the call site because how far down is ALLOWED depends on the
// baseline (the camera never goes below kPlayerCamStickMinHeight).
inline float PlayerCamStickHeightOffset(float deviceY) {
  return std::clamp(deviceY, -1.0f, 1.0f) * kPlayerCamStickMaxRaise;
}

// Final camera height = live baseline + right-stick offset, with the two sides
// clamped independently: up may raise at most kPlayerCamStickMaxRaise above the
// baseline, down may never push the camera below kPlayerCamStickMinHeight (so
// downward input is a no-op once the baseline itself sits at the floor).
inline float PlayerCamStickHeight(float baselineHeight, float deviceY) {
  return std::clamp(baselineHeight + PlayerCamStickHeightOffset(deviceY),
                    kPlayerCamStickMinHeight, baselineHeight + kPlayerCamStickMaxRaise);
}

// Smoothed temporary override state, layered on top of the LIVE baseline pose.
// It stores only its own two offsets, never a snapshot of the camera pose, so
// the ball-tracking / carrier / look-ahead baseline keeps moving underneath and
// releasing the stick simply decays the offsets back onto the current baseline.
struct PlayerCamStickOverride {
  radian yawOffset = 0.0f;
  float heightOffset = 0.0f;

  void Reset() {
    yawOffset = 0.0f;
    heightOffset = 0.0f;
  }

  // Advance the offsets. `deviceX` / `deviceY` are the deadzone-filtered right
  // stick deflections in [-1, 1] (screen-right / screen-up positive); a
  // deflected stick tracks its target directly, a released stick eases back to
  // zero with the shared exponential blend (frame-rate independent).
  void Update(float deviceX, float deviceY, float dtSec) {
    float blend = 1.0f;
    if (dtSec > 0.0f)
      blend = 1.0f - std::exp(-dtSec / kPlayerCamStickReturnSec);
    bool active = std::fabs(deviceX) > 0.0f || std::fabs(deviceY) > 0.0f;
    radian targetYaw = PlayerCamStickYawOffset(deviceX);
    float targetHeight = PlayerCamStickHeightOffset(deviceY);
    if (active) {
      yawOffset = targetYaw;
      heightOffset = targetHeight;
    } else {
      yawOffset = yawOffset + (targetYaw - yawOffset) * blend;
      heightOffset = heightOffset + (targetHeight - heightOffset) * blend;
    }
  }
};

// --- Model C: stable input reference ---------------------------------------

// Within-gesture rebase threshold: a held device direction that rotates more
// than this from the direction the gesture started with starts a fresh gesture
// re-anchored to the current camera (a swept stick). Smaller changes (diagonal
// transitions, stick wobble) keep the existing reference so the held input
// stays stable.
const radian kModelCRebaseAngle = 0.25f * pi;  // 45 degrees

// A held directional input is interpreted relative to the camera yaw captured
// when the gesture began, rather than the live (rotating) camera. This is what
// makes "hold UP and the camera swings behind you" keep moving you up the pitch
// instead of flipping to down. The reference only re-captures its yaw when the
// gesture genuinely restarts:
//   - the stick returns to neutral and is pushed again (the neutral->active
//     edge), or
//   - the camera basis is externally invalidated (player switch / perspective
//     change, signalled by a bump of the yaw serial), or
//   - while held, the device direction itself turns substantially (a swept
//     stick starts a fresh gesture re-anchored to the CURRENT camera).
// Only the rotation BASIS is frozen between re-captures; the current device
// direction (and so analog magnitude, diagonals and direction changes) is
// always used.

// Whether the stable-input reference (Model C) is engaged for the current
// frame. Model C freezes the camera yaw a held gesture started from so the
// camera swinging behind a turning ball-carrier does not change the held input's
// meaning. That stability is only wanted while the controlled player CARRIES the
// ball (Player perspective), where the camera follows the carrier's own body
// facing. When the player does NOT carry the ball the Player camera instead
// tracks the ball independently, so a held input must be reinterpreted against
// the LIVE camera yaw every frame -- engaging Model C there is exactly what made
// a held direction keep its stale world meaning while the camera rotated toward
// the ball. Broadcast and Vertical are never carriers of the Player camera and
// always use the live transform.
inline bool EngageModelC(int perspective, bool controlledPlayerIsCarrier) {
  return perspective == (int)e_CameraPerspective_Player && controlledPlayerIsCarrier;
}

struct ModelCInputReference {
  bool active = false;
  Quaternion referenceYaw;
  Vector3 referenceDeviceDir;
  unsigned int yawSerial = 0;

  // Re-anchor to the live camera and remember which device direction the new
  // gesture starts from.
  void Capture(const Quaternion& yaw, const Vector3& deviceDir) {
    active = true;
    referenceYaw = yaw;
    referenceDeviceDir = deviceDir;
  }

  // The rotation basis was invalidated (player switch / perspective change).
  void Invalidate() { active = false; }

  void Reset() {
    active = false;
    referenceDeviceDir = Vector3();
    yawSerial = 0;
  }

  // Transform a device direction into world space. While a reference is held it
  // goes through the CAPTURED yaw; otherwise it falls back to the live camera.
  // `engaged` lets the caller force the live transform for a Player-perspective
  // non-carrier even while a reference happens to still be marked active (the
  // carrier gate in EngageModelC); when engaged is false the captured basis is
  // never used.
  Vector3 WorldDirection(const Vector3& deviceDir, const Quaternion& liveCameraYaw,
                         bool engaged = true) const {
    if (active && engaged)
      return CameraRelativeDirection(deviceDir, referenceYaw);
    return CameraRelativeDirection(deviceDir, liveCameraYaw);
  }

  // Advance the reference state machine.
  //   deviceDir   : current raw device direction (already deadzone-filtered)
  //   deviceActive: is the directional input outside its deadzone?
  //   newSerial   : camera yaw serial (bumped on switch / perspective change)
  //   perspective : active camera perspective (Model C is Player-only)
  //   yaw         : live camera yaw-only orientation
  void Update(const Vector3& deviceDir, bool deviceActive, unsigned int newSerial,
              int perspective, const Quaternion& yaw) {
    // Model C is strictly Player-perspective. Other perspectives never touch
    // the reference; leaving Player mode discards it so re-entry recaptures.
    if (perspective != (int)e_CameraPerspective_Player) {
      if (active) Invalidate();
      yawSerial = newSerial;
      return;
    }

    if (deviceActive) {
      if (!active) {
        // Neutral -> active edge: start a fresh gesture at the current camera.
        yawSerial = newSerial;
        Capture(yaw, deviceDir);
        return;
      }
      bool basisInvalidated = (newSerial != yawSerial);
      bool turned = DeviceDirectionChanged(deviceDir);
      if (basisInvalidated || turned) {
        yawSerial = newSerial;
        Capture(yaw, deviceDir);
      }
      return;
    }

    // Released to neutral: clear so the next push recaptures.
    if (active) Invalidate();
    yawSerial = newSerial;
  }

 private:
  // Has the held device direction rotated more than kModelCRebaseAngle from the
  // direction the current gesture started with? A substantial sweep is a new
  // gesture (re-anchor); a small wobble is noise (hold the reference).
  bool DeviceDirectionChanged(const Vector3& deviceDir) const {
    float len = deviceDir.GetLength();
    float refLen = referenceDeviceDir.GetLength();
    if (len <= 0.0f || refLen <= 0.0f) return false;
    float dot = (deviceDir.coords[0] * referenceDeviceDir.coords[0] +
                 deviceDir.coords[1] * referenceDeviceDir.coords[1]) / (len * refLen);
    return dot < std::cos(kModelCRebaseAngle);
  }
};

}  // namespace blunted

#endif
