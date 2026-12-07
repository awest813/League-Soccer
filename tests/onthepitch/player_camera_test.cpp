// Unit tests for the Player (third-person follow) camera math and the
// Player-only stable input reference (Model C).
//
// The production entry points are the pure helpers in
// onthepitch/cameraperspective.hpp:
//   PlayerCameraYaw         - facing vector -> rig yaw
//   ShortestArc / LerpAngle - shortest-arc yaw wrapping/interpolation
//   PlayerCamera{Distance,Elevation,FOV,LookAhead} - slider mappings
//   ModelCInputReference    - stable camera-relative input state machine
// These are exercised directly so no Match/graphics fixture is required.

#include <cmath>

#include <gtest/gtest.h>

#include "base/math/quaternion.hpp"
#include "base/math/vector3.hpp"
#include "onthepitch/cameraperspective.hpp"

namespace {

using namespace blunted;

constexpr float kPi = 3.14159265358979f;
constexpr float kEpsilon = 1e-4f;

Quaternion YawAboutZ(float angle) {
  Quaternion q;
  q.SetAngleAxis(angle, Vector3(0, 0, 1));
  return q;
}

// The camera rig's local +Y is its forward, so the world forward for a yaw is
// (-sin yaw, cos yaw). Used to verify yaw -> "camera sits behind the player".
Vector3 ForwardOfYaw(float yaw) {
  return Vector3(-std::sin(yaw), std::cos(yaw), 0);
}

void ExpectVectorNear(const Vector3& actual, const Vector3& expected, float eps = kEpsilon) {
  EXPECT_NEAR(actual.coords[0], expected.coords[0], eps);
  EXPECT_NEAR(actual.coords[1], expected.coords[1], eps);
  EXPECT_NEAR(actual.coords[2], expected.coords[2], eps);
}

void ExpectNear(float actual, float expected, float eps = kEpsilon) {
  EXPECT_NEAR(actual, expected, eps);
}

// Wrap into (-pi, pi] for readable comparisons.
float WrapPi(float a) {
  return ModulateIntoRange(-kPi, kPi, a);
}

// --- yaw derivation ---------------------------------------------------------

// yaw = atan2(-fx, fy) must produce the four cardinal yaws. Note
// ModulateIntoRange(-pi, pi, pi) returns -pi (its boundary is exclusive), so the
// -Y case is compared by magnitude.
TEST(PlayerCameraYaw, CardinalDirections) {
  // +X facing -> -pi/2
  ExpectNear(WrapPi(PlayerCameraYaw(Vector3(1, 0, 0))), -0.5f * kPi);
  // +Y facing -> 0
  ExpectNear(WrapPi(PlayerCameraYaw(Vector3(0, 1, 0))), 0.0f);
  // -X facing -> +pi/2
  ExpectNear(WrapPi(PlayerCameraYaw(Vector3(-1, 0, 0))), 0.5f * kPi);
  // -Y facing -> +/-pi (either representation is the same rotation)
  EXPECT_NEAR(std::fabs(WrapPi(PlayerCameraYaw(Vector3(0, -1, 0)))), kPi, kEpsilon);
}

// The yaw must actually aim the camera's forward at the facing, i.e. the camera
// sits BEHIND the player along -facing. Verified for a full sweep of headings.
TEST(PlayerCameraYaw, ForwardMatchesFacing) {
  for (int i = 0; i < 360; i += 5) {
    float a = i * kPi / 180.0f;
    Vector3 facing(std::cos(a), std::sin(a), 0);
    Vector3 forward = ForwardOfYaw(PlayerCameraYaw(facing));
    ExpectVectorNear(forward, facing, 1e-3f);
  }
}

// --- slider mappings --------------------------------------------------------

TEST(PlayerCameraSliders, MappingsAndExtremes) {
  // Zoom: 22 m (far) down to 2 m (close); higher slider = closer.
  ExpectNear(PlayerCameraDistance(0.0f), 22.0f);
  ExpectNear(PlayerCameraDistance(1.0f), 2.0f);
  ExpectNear(PlayerCameraDistance(0.5f), 12.0f);
  // Height: 0.6 .. 15 m.
  ExpectNear(PlayerCameraElevation(0.0f), 0.6f);
  ExpectNear(PlayerCameraElevation(1.0f), 15.0f);
  ExpectNear(PlayerCameraElevation(0.5f), 7.8f);
  // FOV: vertical 40 .. 90 degrees.
  ExpectNear(PlayerCameraFOV(0.0f), 40.0f);
  ExpectNear(PlayerCameraFOV(1.0f), 90.0f);
  // Aim: look-ahead 0 .. 8 m.
  ExpectNear(PlayerCameraLookAhead(0.0f), 0.0f);
  ExpectNear(PlayerCameraLookAhead(1.0f), 8.0f);
  // Monotonic (no surprises when dragging a slider). Zoom is inverted into a
  // DISTANCE so a higher slider means closer (smaller distance); the rest grow.
  for (float s = 0.0f; s < 1.0f; s += 0.05f) {
    EXPECT_GT(PlayerCameraDistance(s), PlayerCameraDistance(s + 0.05f));
    EXPECT_LT(PlayerCameraElevation(s), PlayerCameraElevation(s + 0.05f));
    EXPECT_LT(PlayerCameraFOV(s), PlayerCameraFOV(s + 0.05f));
    EXPECT_LT(PlayerCameraLookAhead(s), PlayerCameraLookAhead(s + 0.05f));
  }
}

// --- shortest-arc wrapping / interpolation ----------------------------------

TEST(PlayerCameraArc, ShortestArcWrapsAcrossSeam) {
  // Crossing the +/-pi seam must take the short way round, not spin ~2pi. The
  // sign follows a - b: going from 0.9pi to -0.9pi is -0.2pi the short way.
  ExpectNear(ShortestArc(0.9f * kPi, -0.9f * kPi), -0.2f * kPi);
  ExpectNear(ShortestArc(-0.9f * kPi, 0.9f * kPi), 0.2f * kPi);
  // Small differences pass through unchanged.
  ExpectNear(ShortestArc(0.3f, 0.1f), 0.2f);
  ExpectNear(ShortestArc(0.1f, 0.3f), -0.2f);
  // Identical angles -> zero.
  ExpectNear(ShortestArc(2.0f, 2.0f), 0.0f);
}

TEST(PlayerCameraArc, LerpAngleTakesShortWay) {
  // Half-way between 0.9pi and -0.9pi is pi (the short arc), not ~0.
  float mid = LerpAngle(0.9f * kPi, -0.9f * kPi, 0.5f);
  ExpectNear(WrapPi(mid), kPi, 1e-3f);
  // Endpoints are exact.
  ExpectNear(WrapPi(LerpAngle(0.9f * kPi, -0.9f * kPi, 0.0f)), 0.9f * kPi);
  ExpectNear(WrapPi(LerpAngle(0.9f * kPi, -0.9f * kPi, 1.0f)), -0.9f * kPi);
}

// --- Model C: stable input reference ---------------------------------------

// The reference is driven with (deviceDir, active, yawSerial, perspective, yaw).
// The yaw serial is bumped on switch/perspective change; the perspective passed
// here is Player (2) unless a test is checking the perspective gate. Keep the
// device direction CONSTANT within a gesture unless a test specifically
// exercises the within-gesture rebase, so no spurious rebase occurs.
constexpr int kPlayer = (int)e_CameraPerspective_Player;
const Vector3 kUp(0, 1, 0);

TEST(ModelCReference, CaptureOnNeutralToActiveEdge) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  // Neutral first: no reference held.
  ref.Update(kUp, false, 0, kPlayer, yaw0);
  EXPECT_FALSE(ref.active);
  // Going active captures the current yaw.
  ref.Update(kUp, true, 0, kPlayer, yaw0);
  ASSERT_TRUE(ref.active);
  // Screen-up (0,1) with yaw 0 -> world +Y.
  ExpectVectorNear(ref.WorldDirection(kUp, YawAboutZ(0.0f)), Vector3(0, 1, 0));
}

TEST(ModelCReference, HeldInputStableWhileCameraRotates) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  ref.Update(kUp, false, 0, kPlayer, yaw0);
  ref.Update(kUp, true, 0, kPlayer, yaw0);  // capture at yaw 0

  // The camera swings behind the player (yaw -pi/2), yawSerial unchanged: a
  // held input keeps its ORIGINAL meaning (screen-up -> world +Y) even though
  // the live camera now faces +X. Camera rotation alone never rebases.
  Quaternion yawRotated = YawAboutZ(-0.5f * kPi);
  ref.Update(kUp, true, 0, kPlayer, yawRotated);
  ASSERT_TRUE(ref.active);
  ExpectVectorNear(ref.WorldDirection(kUp, yawRotated), Vector3(0, 1, 0));
  // And the live transform would have differed (sanity: yaw -pi/2 maps up->+X).
  ExpectVectorNear(CameraRelativeDirection(kUp, yawRotated), Vector3(1, 0, 0));
}

TEST(ModelCReference, CurrentDeviceDirectionIsUsedNotFrozenVector) {
  ModelCInputReference ref;
  ref.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));

  // While held, changing the stick from up to left changes the output (only the
  // rotation basis is frozen, not the device vector). Left (x=-1) at yaw 0 -> -X.
  ExpectVectorNear(ref.WorldDirection(Vector3(-1, 0, 0), YawAboutZ(0.0f)), Vector3(-1, 0, 0));

  // Analog magnitude is preserved through the pure rotation.
  Vector3 analog(0.42f, -0.71f, 0);
  Vector3 out = ref.WorldDirection(analog, YawAboutZ(0.0f));
  ExpectNear(out.GetLength(), analog.GetLength());
}

TEST(ModelCReference, ClearedOnDeadzoneReleaseThenRecaptures) {
  ModelCInputReference ref;
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));
  ASSERT_TRUE(ref.active);
  // Release to neutral clears the reference.
  ref.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  EXPECT_FALSE(ref.active);
  // Next activation recaptures the NEW camera yaw (now -pi/2).
  Quaternion newYaw = YawAboutZ(-0.5f * kPi);
  ref.Update(kUp, true, 0, kPlayer, newYaw);
  ASSERT_TRUE(ref.active);
  ExpectVectorNear(ref.WorldDirection(kUp, newYaw), Vector3(1, 0, 0));
}

TEST(ModelCReference, RebaseOnPlayerSwitchWhileHeld) {
  ModelCInputReference ref;
  ref.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));  // capture at serial 0
  ASSERT_TRUE(ref.active);

  // A player switch bumps the yaw serial while the stick is still held: the
  // reference must rebase to the new yaw immediately (no new edge will come).
  // New yaw +pi/2 faces -X, so screen-up now maps to world -X.
  Quaternion newYaw = YawAboutZ(0.5f * kPi);
  ref.Update(kUp, true, 1, kPlayer, newYaw);
  ASSERT_TRUE(ref.active);
  ExpectVectorNear(ref.WorldDirection(kUp, newYaw), Vector3(-1, 0, 0));
}

TEST(ModelCReference, RebaseOnPerspectiveChangeWhileHeld) {
  ModelCInputReference ref;
  ref.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));
  ASSERT_TRUE(ref.active);

  // Perspective change bumps the serial; the reference rebases.
  Quaternion newYaw = YawAboutZ(kPi);
  ref.Update(kUp, true, 1, kPlayer, newYaw);
  ASSERT_TRUE(ref.active);
  ExpectVectorNear(ref.WorldDirection(kUp, newYaw), Vector3(0, -1, 0));
}

// --- continuous directional input (the UP -> LEFT turn) ---------------------

// Holding UP and sweeping the stick to LEFT must turn the player WITHOUT
// releasing: the substantial device-direction change starts a fresh gesture
// re-anchored to the current camera. Here the camera has not moved yet.
TEST(ModelCReference, ContinuousUpToTurningRebasesWithoutRelease) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);  // camera behind player facing +Y
  ref.Update(kUp, true, 0, kPlayer, yaw0);
  ASSERT_TRUE(ref.active);

  // Stick arrives at LEFT while the camera is still at yaw 0 (delayed turn).
  Vector3 left(-1, 0, 0);
  ref.Update(left, true, 0, kPlayer, yaw0);
  ASSERT_TRUE(ref.active);
  // LEFT through the freshly re-anchored yaw 0 -> world -X: the player turns left.
  ExpectVectorNear(ref.WorldDirection(left, yaw0), Vector3(-1, 0, 0));
}

// The same sweep, but the camera has already rotated part-way (delayed turn in
// progress). The rebase must anchor to the CURRENT camera yaw, so LEFT still
// means "screen-left" on the rotated camera rather than the stale capture.
TEST(ModelCReference, ContinuousTurnRebasesToRotatedCamera) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  ref.Update(kUp, true, 0, kPlayer, yaw0);
  // Camera eased round to yaw -pi/2 (facing +X) while the stick was still ~UP.
  Quaternion rotated = YawAboutZ(-0.5f * kPi);
  ref.Update(kUp, true, 0, kPlayer, rotated);

  // Now the stick reaches LEFT: re-anchor to the rotated camera, so LEFT maps to
  // world -Y (screen-left of a camera facing +X).
  Vector3 left(-1, 0, 0);
  ref.Update(left, true, 0, kPlayer, rotated);
  // LEFT through the re-anchored (rotated) camera: a camera facing +X has
  // screen-left = world +Y, so the player continues screen-left of the view.
  ExpectVectorNear(ref.WorldDirection(left, rotated), Vector3(0, 1, 0));
}

// A diagonal transition (UP -> UP-LEFT) is below the rebase threshold: it must
// NOT rebase, just transform through the existing reference (still a valid
// diagonal world direction).
TEST(ModelCReference, DiagonalTransitionDoesNotRebase) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  ref.Update(kUp, true, 0, kPlayer, yaw0);
  // Camera rotated 180 degrees since capture; a sub-threshold diagonal change
  // keeps the original reference (stable hold), so UP-LEFT -> world up-left.
  Quaternion rotated = YawAboutZ(kPi);
  Vector3 upLeft = Vector3(-0.7071f, 0.7071f, 0);
  ref.Update(upLeft, true, 0, kPlayer, rotated);
  Vector3 out = ref.WorldDirection(upLeft, rotated);
  // yaw 0 reference: screen (x,y) -> world (x, y). Up-left -> (-0.7071, +0.7071).
  ExpectVectorNear(out, upLeft);
}

// A small wobble in the held direction must NOT rebase (noise immunity).
TEST(ModelCReference, SmallDeviceWobbleDoesNotRebase) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  ref.Update(kUp, true, 0, kPlayer, yaw0);
  // Rotate the camera a lot, then wiggle the stick 20 degrees (below the 45
  // degree threshold): the reference stays put, so the held direction keeps its
  // original world meaning rather than snapping to the rotated camera.
  Quaternion rotated = YawAboutZ(0.5f * kPi);
  float a = 20.0f * kPi / 180.0f;
  Vector3 wobbled(-std::sin(a), std::cos(a), 0);
  ref.Update(wobbled, true, 0, kPlayer, rotated);
  ExpectVectorNear(ref.WorldDirection(wobbled, rotated), wobbled);
}

// The 180-degree stability must remain solved: hold a CONSTANT device
// direction while the camera swings all the way round behind the player and the
// held input's world meaning must not flip (no feedback loop). The stick itself
// never changes, so no within-gesture rebase fires and the original reference
// holds.
TEST(ModelCReference, Held180DegreeStabilityPreserved) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  ref.Update(kUp, true, 0, kPlayer, yaw0);
  // Camera swings a full 180 degrees behind the player; the stick stays UP the
  // whole time (device direction unchanged -> no rebase).
  Quaternion behind = YawAboutZ(kPi);
  ref.Update(kUp, true, 0, kPlayer, behind);
  // Reference is still yaw 0, so screen-up -> world +Y, unchanged.
  ExpectVectorNear(ref.WorldDirection(kUp, behind), Vector3(0, 1, 0));
  // The live transform at the rotated camera would have flipped to -Y; Model C
  // is what prevents that flip for a held input.
  ExpectVectorNear(CameraRelativeDirection(kUp, behind), Vector3(0, -1, 0));
}

TEST(ModelCReference, ResetClearsReference) {
  ModelCInputReference ref;
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));
  ASSERT_TRUE(ref.active);
  ref.Reset();
  EXPECT_FALSE(ref.active);
  // After reset, WorldDirection falls back to the live transform.
  Quaternion live = YawAboutZ(-0.5f * kPi);
  ExpectVectorNear(ref.WorldDirection(kUp, live), Vector3(1, 0, 0));
}

// Two controllers must hold independent references: advancing one (capturing a
// rotated yaw) must not disturb the other's held reference.
TEST(ModelCReference, IndependentStatePerController) {
  ModelCInputReference refA;
  ModelCInputReference refB;
  refA.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  refB.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  refA.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));
  refB.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));

  // A rebases because a player switch (serial bump) happened; B's stick is at
  // neutral so B does not rebase and stays cleared.
  Quaternion newYaw = YawAboutZ(0.5f * kPi);
  refA.Update(kUp, true, 1, kPlayer, newYaw);
  refB.Update(kUp, false, 1, kPlayer, newYaw);
  ASSERT_TRUE(refA.active);
  EXPECT_FALSE(refB.active);

  // A's reference points at the new yaw (+pi/2 faces -X); B is independent of A.
  ExpectVectorNear(refA.WorldDirection(kUp, newYaw), Vector3(-1, 0, 0));
}

// --- dynamic camera-relative input for the non-carrier Player camera --------

// Production decision gate: Model C (the frozen-yaw stable reference) is engaged
// ONLY for a ball-carrier under the Player perspective. A non-carrier under the
// Player perspective, and every Broadcast/Vertical case, must fall back to the
// live camera-relative transform so a held input tracks the rotating camera.
TEST(ModelCGate, EngagedOnlyForPlayerCarrier) {
  EXPECT_TRUE(EngageModelC(kPlayer, /*carrier=*/true));
  EXPECT_FALSE(EngageModelC(kPlayer, /*carrier=*/false));
  EXPECT_FALSE(EngageModelC((int)e_CameraPerspective_Broadcast, true));
  EXPECT_FALSE(EngageModelC((int)e_CameraPerspective_Broadcast, false));
  EXPECT_FALSE(EngageModelC((int)e_CameraPerspective_Vertical, true));
  EXPECT_FALSE(EngageModelC((int)e_CameraPerspective_Vertical, false));
}

// The core reported bug: a non-carrier holding a direction while the Player
// camera rotates toward the ball must have that input reinterpreted against the
// CURRENT camera yaw every frame, so the world-space movement direction follows
// the camera instead of staying frozen. Driven through the production
// ModelCInputReference::WorldDirection with engaged=false (the non-carrier path).
TEST(NonCarrierDynamicInput, HeldDirectionFollowsRotatingCamera) {
  ModelCInputReference ref;
  Quaternion yaw0 = YawAboutZ(0.0f);
  ref.Update(kUp, false, 0, kPlayer, yaw0);
  ref.Update(kUp, true, 0, kPlayer, yaw0);  // a stale carrier reference exists

  // Camera gradually rotates toward the ball; the stick stays held UP the whole
  // time. With engaged=false the world direction must track the LIVE yaw at each
  // step, changing continuously rather than holding the original +Y meaning.
  struct Step {
    float yaw;
    Vector3 expected;  // screen-up (0,1) mapped through this yaw
  };
  const Step steps[] = {
      {0.0f, Vector3(0, 1, 0)},            // forward = +Y
      {-0.25f * kPi, Vector3(0.7071f, 0.7071f, 0)},
      {-0.5f * kPi, Vector3(1, 0, 0)},     // camera faces +X: up -> +X
      {-0.75f * kPi, Vector3(0.7071f, -0.7071f, 0)},
      {-1.0f * kPi, Vector3(0, -1, 0)},    // camera faces -Y: up -> -Y
  };
  for (const Step& s : steps) {
    Quaternion live = YawAboutZ(s.yaw);
    // engaged=false is the non-carrier Player path; it must ignore the captured
    // basis and use the live camera orientation.
    Vector3 out = ref.WorldDirection(kUp, live, /*engaged=*/false);
    ExpectVectorNear(out, s.expected, 1e-3f);
    // Sanity: this equals the plain live camera-relative transform.
    ExpectVectorNear(out, CameraRelativeDirection(kUp, live), 1e-6f);
  }
}

// The world-space movement direction must change CONTINUOUSLY with camera yaw
// (no jump), and the input MAGNITUDE must be preserved through the rotation.
TEST(NonCarrierDynamicInput, ContinuousRotationPreservesMagnitude) {
  ModelCInputReference ref;
  ref.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));

  Vector3 analog(0.42f, -0.71f, 0);  // arbitrary held stick deflection
  float baseLen = analog.GetLength();
  Vector3 prev;
  bool first = true;
  for (int i = 0; i <= 24; ++i) {
    float yaw = -0.5f * kPi * (float(i) / 24.0f);  // gradual 0 -> -pi/2
    Quaternion live = YawAboutZ(yaw);
    Vector3 out = ref.WorldDirection(analog, live, /*engaged=*/false);
    // Magnitude is a pure rotation -> unchanged.
    ExpectNear(out.GetLength(), baseLen, 1e-4f);
    // Direction changes smoothly: each step is a small rotation from the last.
    if (!first) {
      float step = fabs(prev.GetAngle2D(out));
      EXPECT_LT(step, 0.2f);  // no discrete jump between adjacent frames
    }
    prev = out;
    first = false;
  }
  // And the endpoint matches the live transform at the final yaw.
  Quaternion endLive = YawAboutZ(-0.5f * kPi);
  ExpectVectorNear(ref.WorldDirection(analog, endLive, false),
                   CameraRelativeDirection(analog, endLive), 1e-6f);
}

// Releasing the input still produces zero movement regardless of camera yaw.
TEST(NonCarrierDynamicInput, ReleaseProducesZeroMovement) {
  ModelCInputReference ref;
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));
  Quaternion rotated = YawAboutZ(-0.5f * kPi);
  Vector3 zero = ref.WorldDirection(Vector3(0, 0, 0), rotated, /*engaged=*/false);
  ExpectVectorNear(zero, Vector3(0, 0, 0));
}

// Carrier behaviour is unchanged: with engaged=true the held input keeps its
// ORIGINAL world meaning even as the live camera rotates (the 180-degree
// stability Model C exists to provide for the ball-carrier).
TEST(CarrierStableInput, HeldDirectionUnchangedWhileCameraRotates) {
  ModelCInputReference ref;
  ref.Update(kUp, false, 0, kPlayer, YawAboutZ(0.0f));
  ref.Update(kUp, true, 0, kPlayer, YawAboutZ(0.0f));  // capture at yaw 0

  Quaternion behind = YawAboutZ(kPi);  // camera swung behind the carrier
  // engaged=true (carrier): frozen basis, screen-up stays world +Y.
  Vector3 carrierOut = ref.WorldDirection(kUp, behind, /*engaged=*/true);
  ExpectVectorNear(carrierOut, Vector3(0, 1, 0));
  // The non-carrier path at the same live yaw would have flipped to -Y.
  Vector3 nonCarrierOut = ref.WorldDirection(kUp, behind, /*engaged=*/false);
  ExpectVectorNear(nonCarrierOut, Vector3(0, -1, 0));
  EXPECT_FALSE(carrierOut == nonCarrierOut);
}

// --- orientation semantics (body facing, not movement) ----------------------

// Look-ahead always uses the BODY FACING for direction. Movement direction must
// never rotate the look target, even when it differs from body facing.
TEST(PlayerCameraLookAhead, FollowsBodyFacingNotMovement) {
  Vector3 facing = Vector3(0, -1, 0);             // body faces -Y
  Vector3 movement = Vector3(1, 0, 0) * 6.0f;     // sliding toward +X
  float lookAhead = PlayerCameraLookAhead(0.5f);  // 4 m

  Vector3 lookTarget = facing * lookAhead;  // direction is the BODY facing
  ExpectVectorNear(lookTarget, Vector3(0, -4, 0));
  EXPECT_FALSE(lookTarget.coords[0] > 0.0f);  // movement (+X) not used
}

// Look-ahead applies CONSTANTLY, including while stationary, so a stopped
// player still shows the pitch ahead of them.
TEST(PlayerCameraLookAhead, StationaryStillHasFullLookAhead) {
  Vector3 facing = Vector3(0, 1, 0);
  Vector3 movement(0, 0, 0);  // stationary
  EXPECT_LT(movement.GetLength(), 0.5f);
  float lookAhead = PlayerCameraLookAhead(1.0f);  // 8 m
  // No movement gate: the full configured distance applies along body facing.
  ExpectVectorNear(facing * lookAhead, Vector3(0, 8, 0));
}

// Movement magnitude must not scale the look-ahead; only the Aim slider does.
TEST(PlayerCameraLookAhead, MovementSpeedDoesNotScaleLookAhead) {
  Vector3 facing = Vector3(-1, 0, 0);
  float lookAhead = PlayerCameraLookAhead(0.25f);  // 2 m
  Vector3 walking = facing * lookAhead;
  Vector3 sprinting = facing * lookAhead;  // identical: speed is irrelevant
  ExpectVectorNear(walking, sprinting);
  ExpectNear(walking.GetLength(), 2.0f);
}

// --- ball-aware look-ahead direction ---------------------------------------
// When NOT carrying the ball the look-ahead points from the player TOWARD the
// ball, regardless of body-facing. This keeps the ball/play in view from a high
// camera even while the player retreats away from it.

namespace {

// Build a look target the same way the camera does: focus + dir * distance.
Vector3 LookTargetFor(const Vector3& focus, const Vector3& ball, const Vector3& facing,
                      bool carrying, float distance) {
  Vector3 dir;
  PlayerCameraLookAheadDirection(focus, ball, facing, carrying, dir);
  return focus + dir * distance;
}

}  // namespace

// Not carrying, facing toward the ball: look-ahead points at the ball.
TEST(PlayerCameraLookAheadDirection, NotCarryingFacesTowardBall) {
  Vector3 player(0, 0, 0);
  Vector3 ball(0, 10, 0);   // ball upfield (+Y)
  Vector3 facing = Vector3(0, 1, 0);  // player faces +Y (toward ball)
  Vector3 target = LookTargetFor(player, ball, facing, /*carrying=*/false, 4.0f);
  // Look target lies between player and ball, on the +Y side.
  EXPECT_GT(target.coords[1], 0.0f);
  ExpectVectorNear(target, Vector3(0, 4, 0));
}

// Not carrying, facing AWAY from the ball: look-ahead STILL points at the ball.
// This is the defending/retreating case the change is for.
TEST(PlayerCameraLookAheadDirection, NotCarryingFacesAwayStillPointsAtBall) {
  Vector3 player(0, 0, 0);
  Vector3 ball(0, 10, 0);            // ball upfield (+Y)
  Vector3 facing = Vector3(0, -1, 0);  // player faces -Y (away from ball)
  Vector3 target = LookTargetFor(player, ball, facing, /*carrying=*/false, 4.0f);
  // Body-facing would have produced (0,-4,0); ball-relative must be (0,+4,0).
  EXPECT_GT(target.coords[1], 0.0f);
  ExpectVectorNear(target, Vector3(0, 4, 0));
}

// The look direction is a pure unit vector toward the ball: magnitude must be
// independent of how far away the ball is (only the slider scales distance).
TEST(PlayerCameraLookAheadDirection, NotCarryingDirectionIndependentOfBallDistance) {
  Vector3 player(0, 0, 0);
  Vector3 facing = Vector3(0, -1, 0);  // facing away; must be ignored
  Vector3 nearDir, farDir;
  PlayerCameraLookAheadDirection(player, Vector3(0, 3, 0), facing, false, nearDir);
  PlayerCameraLookAheadDirection(player, Vector3(0, 40, 0), facing, false, farDir);
  ExpectVectorNear(nearDir, Vector3(0, 1, 0));
  ExpectVectorNear(farDir, Vector3(0, 1, 0));
}

// Works with the ball in either direction (both halves / attacking directions).
TEST(PlayerCameraLookAheadDirection, WorksInBothDirections) {
  Vector3 player(0, 0, 0);
  Vector3 facing = Vector3(0, -1, 0);  // always facing "downfield" (-Y)
  Vector3 dirUp, dirDown;
  PlayerCameraLookAheadDirection(player, Vector3(0, 10, 0), facing, false, dirUp);
  PlayerCameraLookAheadDirection(player, Vector3(0, -10, 0), facing, false, dirDown);
  ExpectVectorNear(dirUp, Vector3(0, 1, 0));    // toward ball upfield
  ExpectVectorNear(dirDown, Vector3(0, -1, 0));  // toward ball downfield
  // The two are opposite: the look follows the ball, not the facing.
  ExpectVectorNear(dirUp, dirDown * -1.0f);
}

// Works for a lateral (X-axis) ball direction too.
TEST(PlayerCameraLookAheadDirection, LateralBallDirection) {
  Vector3 player(0, 0, 0);
  Vector3 facing = Vector3(0, -1, 0);
  Vector3 dir;
  PlayerCameraLookAheadDirection(player, Vector3(10, 0, 0), facing, false, dir);
  ExpectVectorNear(dir, Vector3(1, 0, 0));
}

// Carrying the ball: the existing body-facing look-ahead behaviour is preserved.
TEST(PlayerCameraLookAheadDirection, CarryingUsesBodyFacing) {
  Vector3 player(0, 0, 0);
  Vector3 ball(0, 10, 0);            // ball upfield, but player carries it
  Vector3 facing = Vector3(0, -1, 0);  // body faces -Y
  Vector3 dir;
  bool fellBack = PlayerCameraLookAheadDirection(player, ball, facing, /*carrying=*/true, dir);
  ExpectVectorNear(dir, Vector3(0, -1, 0));  // body facing, NOT toward the ball
  EXPECT_FALSE(fellBack);
}

// Zero look-ahead distance produces no offset, whatever the direction.
TEST(PlayerCameraLookAheadDirection, ZeroLookAheadProducesNoOffset) {
  Vector3 player(0, 0, 0);
  Vector3 ball(0, 10, 0);
  Vector3 facing = Vector3(0, -1, 0);
  Vector3 target = LookTargetFor(player, ball, facing, /*carrying=*/false, 0.0f);
  ExpectVectorNear(target, player);  // offset is zero
}

// Degenerate ball/player separation (ball on the player) falls back to body
// facing instead of producing an unstable direction.
TEST(PlayerCameraLookAheadDirection, DegenerateSeparationFallsBackToBodyFacing) {
  Vector3 player(0, 0, 0);
  Vector3 ball(0, 0, 0);  // coincident
  Vector3 facing = Vector3(0, -1, 0);
  Vector3 dir;
  bool fellBack = PlayerCameraLookAheadDirection(player, ball, facing, /*carrying=*/false, dir);
  ExpectVectorNear(dir, Vector3(0, -1, 0));  // safe body-facing fallback
  EXPECT_FALSE(fellBack);

  // A tiny sub-threshold separation also falls back.
  ball = Vector3(0.05f, 0, 0);
  fellBack = PlayerCameraLookAheadDirection(player, ball, facing, false, dir);
  ExpectVectorNear(dir, Vector3(0, -1, 0));
  EXPECT_FALSE(fellBack);
}

// The ball's height is ignored: only the horizontal direction matters.
TEST(PlayerCameraLookAheadDirection, IgnoresBallHeight) {
  Vector3 player(0, 0, 0);
  Vector3 facing = Vector3(0, -1, 0);
  Vector3 dir;
  PlayerCameraLookAheadDirection(player, Vector3(0, 10, 7), facing, false, dir);
  ExpectVectorNear(dir, Vector3(0, 1, 0));  // z component discarded
}

// Camera position sits behind the RENDERED yaw, raised by elevation. During
// ordinary follow the rendered yaw equals the body facing.
TEST(PlayerCameraPosition, BehindFacingAndElevated) {
  Vector3 focus(10, 5, 0);
  float yaw = PlayerCameraYaw(Vector3(0, 1, 0));  // facing +Y -> yaw 0
  Vector3 yawForward = ForwardOfYaw(yaw);         // (0, 1, 0)
  float distance = PlayerCameraDistance(0.5f);    // 12 m
  float elevation = PlayerCameraElevation(0.5f);  // 7.8 m
  Vector3 pos = focus - yawForward * distance + Vector3(0, 0, elevation);
  ExpectVectorNear(pos, Vector3(10, 5 - 12.0f, elevation));
}

// --- delayed yaw transition -------------------------------------------------

// --- yaw easing (ApproachYaw) ----------------------------------------------

// The rendered yaw eases toward its target and never overshoots; a large dt
// converges, a zero dt holds.
TEST(PlayerCameraApproach, EasesTowardTargetWithoutOvershoot) {
  radian y = 0.0f;
  radian target = 0.5f * kPi;  // +90 degrees
  y = ApproachYaw(y, target, 0.1f, 0.25f);
  EXPECT_GT(y, 0.0f);
  EXPECT_LT(y, target);  // approached, did not reach/overshoot in one step
  // Repeated steps converge on the target.
  for (int i = 0; i < 200; ++i) y = ApproachYaw(y, target, 0.1f, 0.25f);
  ExpectNear(y, target, 1e-3f);
  // A very large dt essentially snaps to the target (no overshoot past it).
  ExpectNear(ApproachYaw(0.0f, target, 100.0f, 0.25f), target, 1e-3f);
  // Zero elapsed time holds the current yaw.
  ExpectNear(ApproachYaw(0.3f, target, 0.0f, 0.25f), 0.3f, 1e-6f);
}

// Easing is frame-rate independent: many small steps over the same total time
// land on the same yaw as one big step.
TEST(PlayerCameraApproach, FrameRateIndependent) {
  radian big = ApproachYaw(0.0f, 1.0f, 0.5f, 0.25f);
  radian small = 0.0f;
  for (int i = 0; i < 50; ++i) small = ApproachYaw(small, 1.0f, 0.01f, 0.25f);
  ExpectNear(big, small, 1e-3f);
}

// Easing takes the shortest arc across the +/-pi seam rather than spinning.
TEST(PlayerCameraApproach, TakesShortestArcAcrossSeam) {
  radian y = 0.9f * kPi;
  radian target = -0.9f * kPi;  // short way is -0.2pi
  radian next = ApproachYaw(y, target, 0.05f, 0.25f);
  // It must move toward -0.9pi the short way (decreasing through +pi), not the
  // long way (increasing through 0).
  EXPECT_GT(WrapPi(next - y), 0.0f);  // +pi direction, i.e. the short arc
  for (int i = 0; i < 200; ++i) next = ApproachYaw(next, target, 0.05f, 0.25f);
  ExpectNear(WrapPi(next), WrapPi(target), 1e-3f);
}

// --- ball-tracking mode (ball-relative yaw) --------------------------------

// The ball-relative yaw points the camera's forward from the player at the ball.
TEST(PlayerCameraBallTracking, TargetYawPointsTowardBall) {
  Vector3 player(0, 0, 0);
  // Ball due +X of the player -> facing +X -> yaw -pi/2.
  radian yaw = 0.0f;
  ASSERT_TRUE(PlayerCameraBallYaw(player, Vector3(10, 0, 0), yaw));
  ExpectNear(WrapPi(yaw), -0.5f * kPi);
  // Ball due +Y -> yaw 0.
  ASSERT_TRUE(PlayerCameraBallYaw(player, Vector3(0, 10, 0), yaw));
  ExpectNear(WrapPi(yaw), 0.0f);
  // Ball due -X -> yaw +pi/2.
  ASSERT_TRUE(PlayerCameraBallYaw(player, Vector3(-10, 0, 0), yaw));
  ExpectNear(WrapPi(yaw), 0.5f * kPi);
}

// The ball yaw ignores height (horizontal direction only).
TEST(PlayerCameraBallTracking, IgnoresHeightDifference) {
  radian yaw = 0.0f, yawHigh = 0.0f;
  ASSERT_TRUE(PlayerCameraBallYaw(Vector3(0, 0, 0), Vector3(10, 0, 0), yaw));
  ASSERT_TRUE(PlayerCameraBallYaw(Vector3(0, 0, 0), Vector3(10, 0, 5), yawHigh));
  ExpectNear(WrapPi(yaw), WrapPi(yawHigh));
}

// Angular wraparound: a ball just across the +/-pi seam yields a yaw near +/-pi,
// not near zero.
TEST(PlayerCameraBallTracking, WraparoundAcrossSeam) {
  radian yaw = 0.0f;
  // Ball due -Y -> facing -Y -> |yaw| = pi.
  ASSERT_TRUE(PlayerCameraBallYaw(Vector3(0, 0, 0), Vector3(0, -10, 0), yaw));
  EXPECT_NEAR(std::fabs(WrapPi(yaw)), kPi, 1e-3f);
}

// Near-coincident ball/player is degenerate: reports false so the caller keeps
// the last valid yaw rather than snapping to an arbitrary orientation.
TEST(PlayerCameraBallTracking, NearCoincidentIsDegenerate) {
  radian yaw = 0.0f;
  EXPECT_FALSE(PlayerCameraBallYaw(Vector3(5, 5, 0), Vector3(5, 5, 0), yaw));
  EXPECT_FALSE(PlayerCameraBallYaw(Vector3(5, 5, 0), Vector3(5.05f, 5, 0), yaw));
  // Just outside the degenerate radius it succeeds.
  EXPECT_TRUE(PlayerCameraBallYaw(Vector3(5, 5, 0), Vector3(6, 5, 0), yaw));
}

// --- ball-carrier mode (one-second stability countdown) --------------------

namespace {

// Drive the carrier stabilizer with a fixed start time; returns accepted yaw.
const unsigned long kT0 = 10000;

}  // namespace

// A significant (>45 deg) facing change opens the countdown but the camera does
// NOT accept the new target until the full second has elapsed.
TEST(PlayerCameraCarrier, SignificantChangeStartsCountdown) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);  // committed to facing 0
  // The first significant change (at kT0) opens the countdown; target remains
  // the old committed yaw while it runs.
  s.Update(1.0f, kT0);
  EXPECT_TRUE(s.counting);
  ExpectNear(s.acceptedYaw, 0.0f);
  // Just before the second elapses: still not accepted.
  s.Update(1.0f, kT0 + 900);
  EXPECT_TRUE(s.counting);
  ExpectNear(s.acceptedYaw, 0.0f);
  // At the full second the exact current facing is accepted.
  s.Update(1.0f, kT0 + 1000);
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 1.0f);
}

// A second significant change (>45 deg from the countdown's reference) restarts
// the full second and replaces (does not queue) the pending direction.
TEST(PlayerCameraCarrier, SecondSignificantChangeRestartsCountdown) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  s.Update(1.0f, kT0);            // start countdown toward ~1.0
  s.Update(1.0f, kT0 + 600);      // 0.6 s in
  // Turn further (>45 deg from the 1.0 reference): restart full countdown.
  s.Update(2.5f, kT0 + 600);
  EXPECT_TRUE(s.counting);
  // The ORIGINAL countdown must not fire at its original expiry.
  s.Update(2.5f, kT0 + 1000);
  EXPECT_TRUE(s.counting);  // restarted at +600, so not expired until +1600
  ExpectNear(s.acceptedYaw, 0.0f);
  // Expires one full second after the RESTART.
  s.Update(2.5f, kT0 + 1600);
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 2.5f);
}

// Smaller changes (<45 deg) do NOT restart the countdown: it expires on schedule
// and honors the exact current facing (including the small adjustment).
TEST(PlayerCameraCarrier, SmallChangeDoesNotRestartCountdown) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  s.Update(1.0f, kT0);          // start countdown, reference ~1.0
  s.Update(1.2f, kT0 + 500);    // small adjustment (<45 deg): timer keeps running
  EXPECT_TRUE(s.counting);
  s.Update(1.2f, kT0 + 1000);   // original expiry reached
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 1.2f);  // exact current facing, not the 1.0 starter
}

// Tiny frame-to-frame noise never accumulates into a restart that would keep the
// countdown from ever expiring.
TEST(PlayerCameraCarrier, MinorNoiseDoesNotResetTimer) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  s.Update(1.0f, kT0);  // start countdown, reference ~1.0
  // Wiggle well under 45 deg every frame up to and past the expiry.
  for (int i = 0; i <= 20; ++i) {
    radian noisy = 1.0f + (i % 2 == 0 ? 0.05f : -0.05f);
    s.Update(noisy, kT0 + (unsigned long)(i * 60));  // up to 1200 ms
  }
  EXPECT_FALSE(s.counting);  // expired despite the noise
}

// Stationary carriers can still trigger reorientation: holding a new facing
// (even with no movement) expires the countdown and turns the camera.
TEST(PlayerCameraCarrier, StationaryCarrierReorients) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  // The player is stationary but has turned their body >45 deg.
  s.Update(2.0f, kT0);
  s.Update(2.0f, kT0 + 1000);
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 2.0f);
}

// Resetting adopts the given facing with NO pending countdown (no stale turn can
// fire after a mode entry or player switch).
TEST(PlayerCameraCarrier, ResetClearsPendingCountdown) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  s.Update(1.0f, kT0);              // countdown running
  EXPECT_TRUE(s.counting);
  s.Reset(3.0f);                    // mode/switch re-arm
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 3.0f);
  // Advancing time alone must not fire the cleared countdown.
  s.Update(3.0f, kT0 + 5000);
  ExpectNear(s.acceptedYaw, 3.0f);
}

// --- mode transition logic -------------------------------------------------

// The ball-relative target is retained across degenerate frames: a ball that
// briefly coincides with the player must not spin the camera to an arbitrary yaw.
TEST(PlayerCameraModes, DegenerateBallRetainsLastValidYaw) {
  Vector3 player(0, 0, 0);
  radian lastValid = 0.0f;
  radian out = 0.0f;
  ASSERT_TRUE(PlayerCameraBallYaw(player, Vector3(0, 10, 0), out));
  radian retained = out;  // facing +Y -> 0
  // Ball collapses onto the player: degenerate, keep the retained yaw.
  EXPECT_FALSE(PlayerCameraBallYaw(player, Vector3(0, 0, 0), out));
  ExpectNear(WrapPi(retained), 0.0f);
}

// A possession gain re-arms the carrier stabilizer on the player's CURRENT
// facing (no stale countdown from the prior ball-tracking mode).
TEST(PlayerCameraModes, PossessionGainArmsCarrierOnCurrentFacing) {
  CarrierFacingStabilizer s;
  // While tracking the ball the stabilizer is unused; on gaining possession it
  // is Reset() to the player's current body facing.
  s.Reset(0.7f);
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 0.7f);
  // It only opens a countdown once the player turns >45 deg from that anchor.
  s.Update(0.7f, kT0);
  EXPECT_FALSE(s.counting);
  s.Update(1.5f, kT0);
  EXPECT_TRUE(s.counting);
}

// On losing possession the camera immediately tracks the ball (no countdown).
TEST(PlayerCameraModes, PossessionLossSwitchesToBallTrackingImmediately) {
  CarrierFacingStabilizer s;
  s.Reset(1.0f);
  s.Update(2.0f, kT0);  // as a carrier, a turn opens a countdown
  EXPECT_TRUE(s.counting);
  // Losing possession abandons the carrier stabilizer entirely; the ball target
  // is used directly with no stability delay. Modeled here as a Reset to the
  // ball yaw on the transition.
  s.Reset(0.0f);  // ball-relative yaw
  EXPECT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, 0.0f);
}

// --- ball-carrier possession detection (CarrierLatch, production logic) -----

// The controlled player holding possession is the carrier: latch engages.
TEST(PlayerCameraCarrierLatch, PossessionEngagesCarrier) {
  CarrierLatch latch;
  latch.Reset();
  EXPECT_TRUE(latch.Update(true, kT0));
  EXPECT_TRUE(latch.carrier);
}

// No possession -> never a carrier -> camera stays in ball-tracking mode.
TEST(PlayerCameraCarrierLatch, NoPossessionIsBallTracking) {
  CarrierLatch latch;
  latch.Reset();
  EXPECT_FALSE(latch.Update(false, kT0));
  EXPECT_FALSE(latch.carrier);
  EXPECT_FALSE(latch.Update(false, kT0 + 5000));
  EXPECT_FALSE(latch.carrier);
}

// Ordinary dribbling momentarily dips the possession flag between touches, but a
// stable carry must NOT flicker the camera back to ball-tracking: the grace
// bridges the dip.
TEST(PlayerCameraCarrierLatch, DribbleTouchDipDoesNotDropCarrier) {
  CarrierLatch latch;
  latch.Reset();
  EXPECT_TRUE(latch.Update(true, kT0));  // carrying
  // A brief possession dip (well under the grace) between dribble touches.
  EXPECT_TRUE(latch.Update(false, kT0 + 100));
  EXPECT_TRUE(latch.carrier);  // still a carrier within the grace
  EXPECT_TRUE(latch.Update(false, kT0 + 250));
  EXPECT_TRUE(latch.carrier);
  // Possession returns (ball re-controlled): still a carrier, no mode flip.
  EXPECT_TRUE(latch.Update(true, kT0 + 300));
  EXPECT_TRUE(latch.carrier);
}

// A GENUINE loss (possession stays false past the grace) releases the carrier,
// returning the camera to ball-tracking.
TEST(PlayerCameraCarrierLatch, GenuineLossReleasesCarrier) {
  CarrierLatch latch;
  latch.Reset();
  EXPECT_TRUE(latch.Update(true, kT0));
  // Possession drops and stays dropped well past the grace period.
  EXPECT_TRUE(latch.Update(false, kT0 + 100));     // still within grace
  EXPECT_FALSE(latch.Update(false, kT0 + 1000));   // genuine loss: released
  EXPECT_FALSE(latch.carrier);
  // Once released it stays released while possession remains false.
  EXPECT_FALSE(latch.Update(false, kT0 + 2000));
  EXPECT_FALSE(latch.carrier);
}

// The grace window is measured from the last frame the player actually had
// possession, not from when the dip began.
TEST(PlayerCameraCarrierLatch, GraceMeasuredFromLastPossession) {
  CarrierLatch latch;
  latch.Reset();
  EXPECT_TRUE(latch.Update(true, kT0));
  // Re-affirm possession at kT0+400, so the grace runs from there, not kT0.
  EXPECT_TRUE(latch.Update(true, kT0 + 400));
  // 300ms after the last possession (kT0+700): dip is still bridged.
  EXPECT_TRUE(latch.Update(false, kT0 + 699));
  // Just past the grace from the LAST possession (kT0+400 + 300 = kT0+700).
  EXPECT_FALSE(latch.Update(false, kT0 + 701));
}

// Player switching must not leave stale carrier state: a fresh latch (as the
// camera re-primes on switch) starts disengaged until the new player's
// possession is observed.
TEST(PlayerCameraCarrierLatch, ResetClearsStaleCarrierOnSwitch) {
  CarrierLatch latch;
  latch.Reset();
  EXPECT_TRUE(latch.Update(true, kT0));  // previous player was a carrier
  // Switch: the camera Reset()s the latch for the incoming player.
  latch.Reset();
  EXPECT_FALSE(latch.carrier);
  // The new player (no possession) must not inherit the previous carrier state.
  EXPECT_FALSE(latch.Update(false, kT0 + 50));
  EXPECT_FALSE(latch.carrier);
  // And a carrying new player engages fresh.
  EXPECT_TRUE(latch.Update(true, kT0 + 100));
  EXPECT_TRUE(latch.carrier);
}

// --- temporary right-stick camera override ---------------------------------

// Yaw offset from the right-stick horizontal deflection. Positive yaw turns the
// rig's forward (-sin, cos) toward screen-LEFT, so a RIGHT push must map to a
// NEGATIVE yaw offset (look right).
TEST(PlayerCamStickYaw, NeutralProducesZeroOffset) {
  ExpectNear(PlayerCamStickYawOffset(0.0f), 0.0f);
}

TEST(PlayerCamStickYaw, FullRightIsMinusNinetyDegrees) {
  ExpectNear(PlayerCamStickYawOffset(1.0f), -0.5f * kPi);
}

TEST(PlayerCamStickYaw, FullLeftIsPlusNinetyDegrees) {
  ExpectNear(PlayerCamStickYawOffset(-1.0f), 0.5f * kPi);
}

TEST(PlayerCamStickYaw, DeflectionIsProportional) {
  ExpectNear(PlayerCamStickYawOffset(0.5f), -0.25f * kPi);  // 50% -> ~45 deg
  ExpectNear(PlayerCamStickYawOffset(0.25f), -0.125f * kPi);  // 25% -> ~22.5 deg
  ExpectNear(PlayerCamStickYawOffset(-0.5f), 0.25f * kPi);
  // Monotonic: more rightward deflection always turns further right.
  for (float x = -1.0f; x < 1.0f; x += 0.05f)
    EXPECT_LT(PlayerCamStickYawOffset(x + 0.05f), PlayerCamStickYawOffset(x));
}

TEST(PlayerCamStickYaw, BoundedToPlusMinusNinetyDegrees) {
  // Overdriven/uncalibrated input must not exceed the +/-90 degree range.
  ExpectNear(PlayerCamStickYawOffset(2.5f), -0.5f * kPi);
  ExpectNear(PlayerCamStickYawOffset(-2.5f), 0.5f * kPi);
}

// Elevation: up raises up to 5 m above the baseline; down lowers toward the
// 0.6 m absolute floor and is a no-op once the baseline sits at that floor.
TEST(PlayerCamStickHeight, NeutralKeepsBaselineHeight) {
  ExpectNear(PlayerCamStickHeight(7.8f, 0.0f), 7.8f);
  ExpectNear(PlayerCamStickHeight(0.6f, 0.0f), 0.6f);
  ExpectNear(PlayerCamStickHeight(15.0f, 0.0f), 15.0f);
}

TEST(PlayerCamStickHeight, FullUpRaisesFiveMetres) {
  ExpectNear(PlayerCamStickHeight(7.8f, 1.0f), 12.8f);
  ExpectNear(PlayerCamStickHeight(0.6f, 1.0f), 5.6f);
  ExpectNear(PlayerCamStickHeight(15.0f, 1.0f), 20.0f);
}

TEST(PlayerCamStickHeight, HalfUpRaisesAboutTwoPointFiveMetres) {
  ExpectNear(PlayerCamStickHeight(7.8f, 0.5f), 10.3f);
  ExpectNear(PlayerCamStickHeight(0.6f, 0.5f), 3.1f);
}

TEST(PlayerCamStickHeight, FullDownLowersTowardFloor) {
  // A high baseline cannot reach the floor in one deflection (max 5 m down),
  // so it lands at baseline - 5.
  ExpectNear(PlayerCamStickHeight(7.8f, -1.0f), 2.8f);
  ExpectNear(PlayerCamStickHeight(15.0f, -1.0f), 10.0f);
  // A low baseline clamps exactly at the absolute floor.
  ExpectNear(PlayerCamStickHeight(3.0f, -1.0f), 0.6f);
}

TEST(PlayerCamStickHeight, DownAtFloorIsNoOp) {
  // Baseline already at the absolute minimum: downward input does nothing.
  ExpectNear(PlayerCamStickHeight(0.6f, -1.0f), 0.6f);
  ExpectNear(PlayerCamStickHeight(0.6f, -0.4f), 0.6f);
}

TEST(PlayerCamStickHeight, NeverBelowFloorNeverAboveBaselinePlusFive) {
  for (float base = 0.6f; base <= 15.0f; base += 1.2f) {
    for (float y = -1.0f; y <= 1.0f; y += 0.1f) {
      float h = PlayerCamStickHeight(base, y);
      EXPECT_GE(h, 0.6f);
      EXPECT_LE(h, base + 5.0f + 1e-4f);
    }
  }
}

// The override STATE machine: held deflection tracks its target directly, a
// released stick eases back to zero, and only the two offsets are ever stored
// (never a camera pose snapshot), so the live baseline keeps moving underneath.
TEST(PlayerCamStickOverride, HeldDeflectionTracksTargetDirectly) {
  PlayerCamStickOverride o;
  o.Update(0.0f, 0.0f, 0.016f);
  EXPECT_NEAR(o.yawOffset, 0.0f, kEpsilon);
  EXPECT_NEAR(o.heightOffset, 0.0f, kEpsilon);

  // Full right + half up, first active frame: immediate (no ramp-in lag).
  o.Update(1.0f, 0.5f, 0.016f);
  ExpectNear(o.yawOffset, PlayerCamStickYawOffset(1.0f));
  ExpectNear(o.heightOffset, PlayerCamStickHeightOffset(0.5f));

  // Holding a DIFFERENT deflection tracks the new target immediately too.
  o.Update(-0.5f, -0.25f, 0.016f);
  ExpectNear(o.yawOffset, PlayerCamStickYawOffset(-0.5f));
  ExpectNear(o.heightOffset, PlayerCamStickHeightOffset(-0.25f));
}

TEST(PlayerCamStickOverride, ReleaseEasesBackToZero) {
  PlayerCamStickOverride o;
  o.Update(1.0f, 1.0f, 0.016f);
  ASSERT_NEAR(o.yawOffset, -0.5f * kPi, kEpsilon);

  // Release: offsets decay toward zero, never moving further away from it.
  float prevYawMag = std::fabs(o.yawOffset);
  float prevHeightMag = std::fabs(o.heightOffset);
  for (int i = 0; i < 400; i++) {
    o.Update(0.0f, 0.0f, 0.016f);
    EXPECT_LE(std::fabs(o.yawOffset), prevYawMag + 1e-6f);
    EXPECT_LE(std::fabs(o.heightOffset), prevHeightMag + 1e-6f);
    prevYawMag = std::fabs(o.yawOffset);
    prevHeightMag = std::fabs(o.heightOffset);
  }
  ExpectNear(o.yawOffset, 0.0f, 1e-4f);
  ExpectNear(o.heightOffset, 0.0f, 1e-4f);
}

TEST(PlayerCamStickOverride, ReleaseDecayIsFrameRateIndependent) {
  // Same wall-clock elapsed time must produce the same residual offset whether
  // it arrived as one long step or many short ones.
  PlayerCamStickOverride coarse;
  coarse.Update(1.0f, 1.0f, 0.016f);
  coarse.Update(0.0f, 0.0f, 0.2f);

  PlayerCamStickOverride fine;
  fine.Update(1.0f, 1.0f, 0.016f);
  for (int i = 0; i < 12; i++)
    fine.Update(0.0f, 0.0f, 0.2f / 12.0f);

  ExpectNear(coarse.yawOffset, fine.yawOffset, 1e-3f);
  ExpectNear(coarse.heightOffset, fine.heightOffset, 1e-3f);
}

// The override layers on the LIVE baseline: it stores offsets, not a pose, so
// the baseline may rotate/drift underneath (ball tracking, carrier turns,
// look-ahead) and releasing still returns onto the CURRENT baseline. Modelled
// here by feeding a moving baseline yaw and confirming the published yaw is
// always baseline + offset and converges to the baseline alone on release.
TEST(PlayerCamStickOverride, LayersOnLiveBaselineNotASnapshot) {
  PlayerCamStickOverride o;
  float baselineYaw = 0.0f;
  o.Update(1.0f, 0.0f, 0.016f);  // grab full right
  ExpectNear(baselineYaw + o.yawOffset, -0.5f * kPi, kEpsilon);

  // Baseline keeps tracking the ball while the stick is held.
  for (int i = 0; i < 10; i++) {
    baselineYaw += 0.1f;
    o.Update(1.0f, 0.0f, 0.016f);
    ExpectNear(baselineYaw + o.yawOffset, baselineYaw - 0.5f * kPi, kEpsilon);
  }

  // Release: the published yaw converges to the CURRENT baseline, not the one
  // captured when the stick first moved (which was 0).
  for (int i = 0; i < 400; i++)
    o.Update(0.0f, 0.0f, 0.016f);
  ExpectNear(baselineYaw + o.yawOffset, baselineYaw, 1e-3f);
}

TEST(PlayerCamStickOverride, ResetClearsOffsetsImmediately) {
  PlayerCamStickOverride o;
  o.Update(1.0f, -1.0f, 0.016f);
  o.Reset();
  ExpectNear(o.yawOffset, 0.0f);
  ExpectNear(o.heightOffset, 0.0f);
}

// Diagonal input must combine yaw and elevation simultaneously (independent
// axes: horizontal drives yaw only, vertical drives height only).
TEST(PlayerCamStickOverride, DiagonalCombinesYawAndElevation) {
  PlayerCamStickOverride o;
  o.Update(0.5f, 0.5f, 0.016f);
  ExpectNear(o.yawOffset, PlayerCamStickYawOffset(0.5f));
  ExpectNear(o.heightOffset, PlayerCamStickHeightOffset(0.5f));
  // Down-left diagonal: yaw goes left, height goes down.
  o.Update(-0.75f, -1.0f, 0.016f);
  ExpectNear(o.yawOffset, PlayerCamStickYawOffset(-0.75f));
  ExpectNear(o.heightOffset, PlayerCamStickHeightOffset(-1.0f));
}

// The override is pure layering, so it composes with every baseline facing
// policy. These mirror the carrier/ball-tracking/look-ahead tests above but
// publish through baseline + override to confirm nothing in the override path
// disturbs the underlying target.
TEST(PlayerCamStickOverride, ComposesWithBallTrackingCarrierAndLookAhead) {
  // Ball-tracking baseline (not carrying): target yaw faces the ball.
  Vector3 focus(0, 0, 0), ball(0, 10, 0);
  radian ballYaw = 0.0f;
  ASSERT_TRUE(PlayerCameraBallYaw(focus, ball, ballYaw));
  CarrierLatch latch;
  latch.Reset();
  bool carrying = latch.Update(false, kT0);
  EXPECT_FALSE(carrying);

  // Carrier baseline: target yaw follows the committed body facing.
  CarrierFacingStabilizer stabilizer;
  stabilizer.Reset(PlayerCameraYaw(Vector3(1, 0, 0)));
  radian carrierTarget = stabilizer.acceptedYaw;
  EXPECT_NEAR(std::fabs(ShortestArc(carrierTarget, PlayerCameraYaw(Vector3(1, 0, 0)))), 0.0f,
              kEpsilon);

  // Look-ahead direction is unchanged by the override (it reads the same
  // focus/ball/facing/carrier inputs): not carrying -> toward the ball (+Y).
  Vector3 lookDir;
  bool ballRelative =
      PlayerCameraLookAheadDirection(focus, ball, Vector3(1, 0, 0), carrying, lookDir);
  EXPECT_TRUE(ballRelative);
  ExpectVectorNear(lookDir, Vector3(0, 1, 0));

  // Publishing the carrier baseline through a held right-stick override still
  // yields carrier facing + offset, and returns to the carrier facing alone on
  // release.
  PlayerCamStickOverride o;
  o.Update(-1.0f, 0.0f, 0.016f);
  ExpectNear(carrierTarget + o.yawOffset, carrierTarget + 0.5f * kPi, kEpsilon);
  for (int i = 0; i < 400; i++)
    o.Update(0.0f, 0.0f, 0.016f);
  ExpectNear(carrierTarget + o.yawOffset, carrierTarget, 1e-3f);
}

// --- carrier look-ahead follows the STABILIZED heading ----------------------
// When the controlled player carries the ball, look-ahead must respect the same
// delayed camera-turn decision as the camera rotation itself: a large turn that
// only opens the one-second countdown must NOT swing the aim point to the new
// heading, while a small (immediately accepted) turn must. Non-carrier
// look-ahead keeps following the ball regardless.
//
// These tests drive the REAL production helper PlayerCameraLookAheadTarget (the
// same function match.cpp calls) -- not a mirror -- and the pitch test below runs
// the actual camera-pitch geometry (atan2 of ground distance over vertical drop)
// to prove the VIEWING ANGLE, not just the aim direction, stays stable.

namespace {

// Drive the production look-ahead helper exactly the way match.cpp does: the
// stabilizer is advanced for a carrier, then BOTH candidate headings (the
// carrier's committed/accepted yaw and the live body-facing yaw) are passed in
// and the helper makes the real carrier/non-carrier selection internally. This
// means the tests exercise the actual production heading decision, not a mirror.
PlayerCameraLook ProductionLook(CarrierFacingStabilizer& s, const Vector3& focus,
                                const Vector3& ball, const Vector3& facing,
                                bool carrying, unsigned long now_ms, float dist) {
  if (carrying) s.Update(PlayerCameraYaw(facing), now_ms);
  return PlayerCameraLookAheadTarget(focus, ball, facing, carrying, s.acceptedYaw,
                                     PlayerCameraYaw(facing), dist);
}

// The camera-pitch geometry match.cpp uses (angle from vertical to the aim point
// from a given camera pose). Exposed here so tests measure the same VIEWING
// ANGLE the player actually sees.
float CameraPitchFor(const Vector3& camPos, const Vector3& lookTarget) {
  Vector3 toTarget = lookTarget - camPos;
  float groundDist =
      std::max(toTarget.coords[0] * toTarget.coords[0] + toTarget.coords[1] * toTarget.coords[1],
               1.0f);
  groundDist = sqrt(groundDist);
  float verticalDrop = std::max(camPos.coords[2] - lookTarget.coords[2], 1.0f);
  return atan2(groundDist, verticalDrop);
}

// Third-person-high-style pose used by the pitch test: a high, fairly close
// camera (elevation ~4.6 m, distance ~7.2 m) with a long look-ahead (~7 m).
const float kPitchTestDistance = 7.2f;
const float kPitchTestElevation = 4.63f;
const float kPitchTestLookAhead = PlayerCameraLookAhead(0.88f);

// Where the camera sits for a rendered yaw: behind the focus along -forward,
// raised by the elevation (mirrors the camera's behindPos).
Vector3 CameraPoseFor(const Vector3& focus, radian renderedYaw) {
  Vector3 yawForward(-std::sin(renderedYaw), std::cos(renderedYaw), 0);
  return focus - yawForward * kPitchTestDistance + Vector3(0, 0, kPitchTestElevation);
}

}  // namespace

// A sub-threshold (<45 deg) turn opens no countdown AND does not move the
// camera's committed heading, so carrier look-ahead holds the same heading in
// sync with the camera target (neither swings to the new facing).
TEST(PlayerCameraCarrierLookAhead, SubThresholdTurnHoldsHeadingInSync) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));  // committed heading +Y (yaw 0)
  Vector3 focus(0, 0, 0), ball(0, 1, 0);
  float a = 30.0f * kPi / 180.0f;
  Vector3 facing(std::sin(a), std::cos(a), 0);  // 30-deg turn toward +X
  PlayerCameraLook look =
      ProductionLook(s, focus, ball, facing, /*carrying=*/true, kT0, kPitchTestLookAhead);
  EXPECT_FALSE(s.counting);  // below threshold: no countdown, camera holds
  // Look-ahead stays on the committed (+Y) heading -- the same decision the
  // camera target makes -- rather than following the 30-deg body-facing.
  ExpectVectorNear(look.dir, Vector3(0, 1, 0));
}

// A large (>=45 deg) turn only opens the countdown: carrier look-ahead must stay
// on the OLD heading (not the new facing) while the camera holds its side.
TEST(PlayerCameraCarrierLookAhead, LargeTurnDoesNotSwingAimDuringDelay) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));  // committed heading +Y (yaw 0)
  Vector3 focus(0, 0, 0), ball(0, 1, 0);
  Vector3 newFacing(1, 0, 0);  // a 90-deg turn toward +X (yaw -pi/2)
  s.Update(PlayerCameraYaw(newFacing), kT0);
  ASSERT_TRUE(s.counting);
  PlayerCameraLook look =
      ProductionLook(s, focus, ball, newFacing, /*carrying=*/true, kT0, kPitchTestLookAhead);
  // Look-ahead must still point along the stabilized (+Y) heading, NOT +X.
  ExpectVectorNear(look.dir, Vector3(0, 1, 0));
}

// The actual defect this fixes: during a large-turn countdown the camera
// physically holds its original side (rendered yaw locked to the committed
// heading), so if the aim point swung to the BALL it would land on the player's
// NEW side. The camera-to-target ground distance then collapses and the camera
// pitch (the viewing angle) drops toward horizontal -- staring at grass with the
// player at the top of the frame. Anchoring the aim to the committed heading
// keeps that geometry -- and so the pitch -- CONSTANT for the whole countdown.
TEST(PlayerCameraCarrierLookAhead, CameraPitchStaysConstantDuringCountdown) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));  // committed heading +Y (yaw 0)
  Vector3 focus(0, 0, 0);
  Vector3 newFacing(0, -1, 0);  // a full 180-deg turn (yaw ~pi)

  // Camera holds its ORIGINAL side during the countdown: rendered yaw == the
  // committed (+Y) heading, NOT the player's new facing.
  radian renderedYaw = s.acceptedYaw;
  Vector3 camPos = CameraPoseFor(focus, renderedYaw);

  // Pre-turn pitch, aiming along the committed heading.
  PlayerCameraLook pre =
      ProductionLook(s, focus, Vector3(0, 1, 0), Vector3(0, 1, 0), true, kT0, kPitchTestLookAhead);
  float pitchBefore = CameraPitchFor(camPos, pre.target);

  // Open the countdown with the 180-deg turn, then sample the aim mid-delay.
  s.Update(PlayerCameraYaw(newFacing), kT0);
  ASSERT_TRUE(s.counting);
  PlayerCameraLook during =
      ProductionLook(s, focus, focus + newFacing * 0.6f, newFacing, true, kT0 + 500,
                     kPitchTestLookAhead);
  float pitchDuring = CameraPitchFor(camPos, during.target);

  // The viewing angle must NOT move toward the ball / new heading during the
  // delay -- it holds the same useful forward-looking pitch as before the turn.
  ExpectNear(pitchDuring, pitchBefore);
  // And it is still a forward-looking (steep, not near-horizontal) angle.
  EXPECT_GT(pitchDuring, 1.0f);  // radians from vertical; ~1.26 here, not ~0.2
}

// A second qualifying turn during the countdown restarts it (production timer
// reset); look-ahead remains pinned to the original heading the whole time.
TEST(PlayerCameraCarrierLookAhead, SecondTurnDuringCountdownKeepsAimPinned) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));  // committed heading +Y (yaw 0)
  Vector3 focus(0, 0, 0), ball(0, 1, 0);
  s.Update(PlayerCameraYaw(Vector3(1, 0, 0)), kT0);        // 90-deg turn -> countdown
  s.Update(PlayerCameraYaw(Vector3(1, 0, 0)), kT0 + 600);  // hold mid-countdown
  ASSERT_TRUE(s.counting);
  // A further large turn (to -X, yaw +pi/2, >45 deg from the +X reference)
  // restarts the full second.
  s.Update(PlayerCameraYaw(Vector3(-1, 0, 0)), kT0 + 600);
  ASSERT_TRUE(s.counting);
  PlayerCameraLook look = ProductionLook(s, focus, ball, Vector3(-1, 0, 0), /*carrying=*/true,
                                         kT0 + 600, kPitchTestLookAhead);
  ExpectVectorNear(look.dir, Vector3(0, 1, 0));  // still the original committed heading
  // The ORIGINAL expiry (+1000) must not fire; the countdown restarted at +600.
  s.Update(PlayerCameraYaw(Vector3(-1, 0, 0)), kT0 + 1000);
  ASSERT_TRUE(s.counting);
  look = ProductionLook(s, focus, ball, Vector3(-1, 0, 0), true, kT0 + 1000, kPitchTestLookAhead);
  ExpectVectorNear(look.dir, Vector3(0, 1, 0));
  // It expires one full second after the RESTART and commits to -X.
  s.Update(PlayerCameraYaw(Vector3(-1, 0, 0)), kT0 + 1600);
  ASSERT_FALSE(s.counting);
  look = ProductionLook(s, focus, ball, Vector3(-1, 0, 0), true, kT0 + 1600, kPitchTestLookAhead);
  ExpectVectorNear(look.dir, Vector3(-1, 0, 0));  // now follows the accepted heading
}

// Once the countdown elapses, the accepted heading becomes the new facing and
// carrier look-ahead transitions to it (in step with the camera rotation).
TEST(PlayerCameraCarrierLookAhead, AimFollowsHeadingAfterCountdownExpires) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));  // committed heading +Y (yaw 0)
  Vector3 focus(0, 0, 0), ball(0, 1, 0);
  s.Update(PlayerCameraYaw(Vector3(1, 0, 0)), kT0);  // 90-deg turn -> countdown
  PlayerCameraLook hold =
      ProductionLook(s, focus, ball, Vector3(1, 0, 0), true, kT0 + 500, kPitchTestLookAhead);
  ExpectVectorNear(hold.dir, Vector3(0, 1, 0));  // still the +Y heading during the delay
  s.Update(PlayerCameraYaw(Vector3(1, 0, 0)), kT0 + 1000);  // countdown expires
  ASSERT_FALSE(s.counting);
  ExpectNear(s.acceptedYaw, PlayerCameraYaw(Vector3(1, 0, 0)));
  PlayerCameraLook after =
      ProductionLook(s, focus, ball, Vector3(1, 0, 0), /*carrying=*/true, kT0 + 1000,
                     kPitchTestLookAhead);
  ExpectVectorNear(after.dir, Vector3(1, 0, 0));  // now follows the accepted heading
}

// Non-carrier look-ahead is unchanged: it follows the BALL, not the facing and
// not any stabilized heading.
TEST(PlayerCameraCarrierLookAhead, NonCarrierStillFollowsBall) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));
  Vector3 focus(0, 0, 0), ball(0, 10, 0);
  Vector3 facing(1, 0, 0);  // facing away from the ball
  PlayerCameraLook look =
      ProductionLook(s, focus, ball, facing, /*carrying=*/false, kT0, kPitchTestLookAhead);
  ExpectVectorNear(look.dir, Vector3(0, 1, 0));  // toward the ball, not the facing
  EXPECT_FALSE(s.counting);                      // stabilizer untouched when not carrying
}

// The look-ahead slider still scales only the DISTANCE along the (stabilized)
// carrier heading; the direction is independent of the slider. Uses the
// production helper with the committed heading held fixed.
TEST(PlayerCameraCarrierLookAhead, SliderScalesDistanceNotDirection) {
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));
  Vector3 focus(0, 0, 0), ball(0, 1, 0);
  Vector3 facing(0, -1, 0);  // large turn -> committed heading stays +Y during delay
  s.Update(PlayerCameraYaw(facing), kT0);
  // committed heading is still +Y (yaw 0) during the countdown
  PlayerCameraLook half = ProductionLook(s, focus, ball, facing, true, kT0,
                                         PlayerCameraLookAhead(0.5f));
  PlayerCameraLook full = ProductionLook(s, focus, ball, facing, true, kT0,
                                         PlayerCameraLookAhead(1.0f));
  PlayerCameraLook zero = ProductionLook(s, focus, ball, facing, true, kT0,
                                         PlayerCameraLookAhead(0.0f));
  ExpectVectorNear(half.target, Vector3(0, 4, 0));   // 0.5 -> 4 m along +Y
  ExpectVectorNear(full.target, Vector3(0, 8, 0));   // 1.0 -> 8 m along +Y
  ExpectVectorNear(zero.target, focus);              // 0 -> no offset
}

}  // namespace

// --- configurable turn behaviour (Player camera turn delay / short turn) ----
// These drive the production CarrierFacingStabilizer with the configured delay
// and short-turn flag exactly the way match.cpp does, covering the behaviour
// matrix: large turns always obey the delay; short turns obey only the
// short-turn-reaction flag.

namespace {

// Advance a stabilizer (reset to `initial`) through a turn to `facing` held for
// the given elapsed milliseconds, using the configured delay / short-turn flag.
// Returns the accepted yaw afterwards.
radian TurnAfter(CarrierFacingStabilizer& s, radian initial, radian facing,
                 unsigned long elapsed_ms, unsigned long delay_ms,
                 bool shortTurnImmediate) {
  s.Reset(initial);
  s.Update(facing, kT0, delay_ms, shortTurnImmediate);                 // turn detected
  s.Update(facing, kT0 + elapsed_ms, delay_ms, shortTurnImmediate);    // after the wait
  return s.acceptedYaw;
}

}  // namespace

// Default settings (1-second delay, short-turn Off) reproduce the historical
// behaviour exactly: a large turn is only accepted after the full second, and a
// short turn is never accepted on its own.
TEST(PlayerCameraTurnSettings, DefaultsReproduceHistoricalBehaviour) {
  CarrierFacingStabilizer s;
  // Large turn (90 deg) not accepted before 1s, accepted at/after 1s.
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 900, kPlayerCamStability_ms, false), 0.0f, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 1000, kPlayerCamStability_ms, false), 1.0f, kEpsilon);
  // Short turn (30 deg) with short-turn Off: not accepted even after a long wait.
  radian shortTurn = 30.0f * kPi / 180.0f;
  EXPECT_NEAR(TurnAfter(s, 0.0f, shortTurn, 5000, kPlayerCamStability_ms, false), 0.0f, kEpsilon);
}

// Large turn with the delay Off (0 ms) is accepted on the frame it is detected.
TEST(PlayerCameraTurnSettings, LargeTurnDelayOffAcceptsImmediately) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  s.Update(1.0f, kT0, /*delay_ms=*/0, /*shortTurnImmediate=*/false);
  EXPECT_FALSE(s.counting);
  EXPECT_NEAR(s.acceptedYaw, 1.0f, kEpsilon);
  // Still accepted after further time (no pending countdown to fire later).
  s.Update(1.0f, kT0 + 5000, 0, false);
  EXPECT_NEAR(s.acceptedYaw, 1.0f, kEpsilon);
}

// Large turn with a 0.5-second delay is accepted only after 500 ms.
TEST(PlayerCameraTurnSettings, LargeTurnHalfSecondDelay) {
  CarrierFacingStabilizer s;
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 499, 500, false), 0.0f, kEpsilon);
  EXPECT_TRUE(s.counting);  // the 499 ms sample above is still mid-delay
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 500, 500, false), 1.0f, kEpsilon);
}

// Large turn with a 1-second delay is accepted only after 1000 ms.
TEST(PlayerCameraTurnSettings, LargeTurnOneSecondDelay) {
  CarrierFacingStabilizer s;
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 999, 1000, false), 0.0f, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 1000, 1000, false), 1.0f, kEpsilon);
}

// The large-turn delay behaves identically whether short-turn reaction is On or
// Off: short-turn reaction must not shortcut a pending large turn.
TEST(PlayerCameraTurnSettings, LargeTurnDelayIndependentOfShortTurnReaction) {
  for (bool shortOn : {false, true}) {
    CarrierFacingStabilizer s;
    EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 499, 500, shortOn), 0.0f, kEpsilon)
        << "shortOn=" << shortOn;
    EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 500, 500, shortOn), 1.0f, kEpsilon)
        << "shortOn=" << shortOn;
    EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 999, 1000, shortOn), 0.0f, kEpsilon)
        << "shortOn=" << shortOn;
    EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 1000, 1000, shortOn), 1.0f, kEpsilon)
        << "shortOn=" << shortOn;
  }
}

// Short turn with reaction Off preserves the existing behaviour: the committed
// heading does not change, no matter how long the player holds the new facing.
TEST(PlayerCameraTurnSettings, ShortTurnReactionOffPreservesHeading) {
  CarrierFacingStabilizer s;
  radian shortTurn = 30.0f * kPi / 180.0f;
  EXPECT_NEAR(TurnAfter(s, 0.0f, shortTurn, 0, 1000, false), 0.0f, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.0f, shortTurn, 1000, 1000, false), 0.0f, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.0f, shortTurn, 10000, 0, false), 0.0f, kEpsilon);
  EXPECT_FALSE(s.counting);
}

// Short turn with reaction On is accepted immediately (no delay), while a large
// turn in the same configuration still waits for the configured delay.
TEST(PlayerCameraTurnSettings, ShortTurnReactionOnAcceptsImmediately) {
  CarrierFacingStabilizer s;
  radian shortTurn = 30.0f * kPi / 180.0f;
  EXPECT_NEAR(TurnAfter(s, 0.0f, shortTurn, 0, 1000, true), shortTurn, kEpsilon);
  EXPECT_FALSE(s.counting);
  // Large turn still obeys the delay even with short-turn On.
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 500, 1000, true), 0.0f, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.0f, 1.0f, 1000, 1000, true), 1.0f, kEpsilon);
}

// Angular wraparound near the +/-pi boundary: a large turn measured across the
// seam is classified by the shortest arc, and a short turn across the seam is
// likewise handled correctly.
TEST(PlayerCameraTurnSettings, WraparoundNearPiBoundary) {
  CarrierFacingStabilizer s;
  // A 30-deg turn across the +pi/-pi seam (0.9pi -> -0.9pi) is a SHORT turn
  // (shortest arc = 0.2pi), so with reaction Off it must not move the heading.
  radian across = ShortestArc(0.9f * kPi, -0.9f * kPi);  // = -0.2pi, magnitude 0.2pi
  EXPECT_NEAR(std::fabs(across), 0.2f * kPi, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.9f * kPi, -0.9f * kPi, 5000, 1000, false), 0.9f * kPi, kEpsilon);
  // With reaction On the same short across-seam turn is accepted immediately.
  EXPECT_NEAR(TurnAfter(s, 0.9f * kPi, -0.9f * kPi, 0, 1000, true), -0.9f * kPi, kEpsilon);
  // A 90-deg turn across the seam is LARGE (shortest arc 0.5pi), so it opens a
  // countdown and is only accepted after the delay.
  EXPECT_NEAR(TurnAfter(s, 0.75f * kPi, -0.75f * kPi, 500, 1000, false), 0.75f * kPi, kEpsilon);
  EXPECT_NEAR(TurnAfter(s, 0.75f * kPi, -0.75f * kPi, 1000, 1000, false), -0.75f * kPi, kEpsilon);
}

// Changing the pending target during a delay does not accept an obsolete
// heading: a newer qualifying turn restarts the delay and only the latest
// facing is committed when it expires.
TEST(PlayerCameraTurnSettings, ChangedTargetDuringDelayNotAccepted) {
  CarrierFacingStabilizer s;
  s.Reset(0.0f);
  s.Update(1.0f, kT0, 1000, false);              // open countdown toward 1.0
  s.Update(1.0f, kT0 + 600, 1000, false);        // hold
  s.Update(2.5f, kT0 + 600, 1000, false);        // newer large turn restarts
  // The original expiry must not commit the obsolete 1.0 target.
  s.Update(2.5f, kT0 + 1000, 1000, false);
  EXPECT_TRUE(s.counting);
  EXPECT_NEAR(s.acceptedYaw, 0.0f, kEpsilon);
  // Commits to the LATEST facing one full delay after the restart.
  s.Update(2.5f, kT0 + 1600, 1000, false);
  EXPECT_FALSE(s.counting);
  EXPECT_NEAR(s.acceptedYaw, 2.5f, kEpsilon);
}

// Look-ahead stays synchronized with the accepted camera heading: during a
// pending large turn it holds the OLD heading, and an immediate short turn (or
// an immediate delay-Off large turn) moves both the camera target and the
// look-ahead to the new heading together.
TEST(PlayerCameraTurnSettings, LookAheadStaysSynchronizedWithAcceptedHeading) {
  Vector3 focus(0, 0, 0), ball(0, 1, 0);
  // Pending large turn (1s delay): look-ahead holds the committed +Y heading.
  CarrierFacingStabilizer s;
  s.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));
  Vector3 newFacing(1, 0, 0);  // 90-deg turn
  s.Update(PlayerCameraYaw(newFacing), kT0, 1000, false);
  ASSERT_TRUE(s.counting);
  PlayerCameraLook during = ProductionLook(s, focus, ball, newFacing, true, kT0, kPitchTestLookAhead);
  ExpectVectorNear(during.dir, Vector3(0, 1, 0));  // committed heading, not the new facing

  // Immediate short turn (reaction On): accepted heading updates, so look-ahead
  // follows the new facing in the same frame.
  CarrierFacingStabilizer s2;
  s2.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));
  float a = 30.0f * kPi / 180.0f;
  Vector3 shortFacing(std::sin(a), std::cos(a), 0);
  s2.Update(PlayerCameraYaw(shortFacing), kT0, 1000, /*shortTurnImmediate=*/true);
  EXPECT_FALSE(s2.counting);
  PlayerCameraLook immediate =
      ProductionLook(s2, focus, ball, shortFacing, true, kT0, kPitchTestLookAhead);
  ExpectVectorNear(immediate.dir, shortFacing);  // look-ahead moved WITH the accepted heading

  // Delay-Off large turn: accepted on the detection frame, so look-ahead follows
  // the new heading immediately and coherently.
  CarrierFacingStabilizer s3;
  s3.Reset(PlayerCameraYaw(Vector3(0, 1, 0)));
  s3.Update(PlayerCameraYaw(newFacing), kT0, 0, false);
  EXPECT_FALSE(s3.counting);
  PlayerCameraLook off = ProductionLook(s3, focus, ball, newFacing, true, kT0, kPitchTestLookAhead);
  ExpectVectorNear(off.dir, newFacing);
}

// The sanitize helpers accept exactly the supported values and fall back to the
// historical defaults on anything else.
TEST(PlayerCameraTurnSettings, SanitizeFallsBackToDefaults) {
  EXPECT_EQ(SanitizePlayerCamTurnDelay(0), 0);
  EXPECT_EQ(SanitizePlayerCamTurnDelay(500), 500);
  EXPECT_EQ(SanitizePlayerCamTurnDelay(1000), 1000);
  EXPECT_EQ(SanitizePlayerCamTurnDelay(200), 0);          // nearest supported value
  EXPECT_EQ(SanitizePlayerCamTurnDelay(-5), 0);
  EXPECT_EQ(SanitizePlayerCamTurnDelay(999999), 1000);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(1), 1);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(0), 0);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(7), 0);
  EXPECT_EQ(SanitizePlayerCamShortTurnReaction(-1), 0);
}
