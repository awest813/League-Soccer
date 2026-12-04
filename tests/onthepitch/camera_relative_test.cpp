// Unit tests for the camera-relative directional input transform used by the
// Vertical gameplay camera (and the identity behavior that preserves Broadcast).
//
// The production entry point is Match::CameraRelativeDirection, which delegates
// to the pure blunted::CameraRelativeDirection(deviceDir, cameraNodeOrientation)
// in onthepitch/cameraperspective.hpp. These tests exercise that pure function
// directly so no Match/graphics fixture is required.

#include <cmath>
#include <gtest/gtest.h>

#include "base/math/quaternion.hpp"
#include "base/math/vector3.hpp"
#include "onthepitch/cameraperspective.hpp"

namespace {

using blunted::CameraRelativeDirection;
using blunted::Quaternion;
using blunted::Vector3;

constexpr float kPi = 3.14159265358979f;
constexpr float kEpsilon = 1e-4f;

// Build the yaw-only cameraNodeOrientation used by a perspective. The gameplay
// camera rig's local +Y is its forward; a yaw of `angle` about world +Z aims the
// forward at (−sin angle, cos angle).
Quaternion YawAboutZ(float angle) {
  Quaternion q;
  q.SetAngleAxis(angle, Vector3(0, 0, 1));
  return q;
}

void ExpectVectorNear(const Vector3& actual, const Vector3& expected) {
  EXPECT_NEAR(actual.coords[0], expected.coords[0], kEpsilon);
  EXPECT_NEAR(actual.coords[1], expected.coords[1], kEpsilon);
  EXPECT_NEAR(actual.coords[2], expected.coords[2], kEpsilon);
}

float Length(const Vector3& v) {
  return std::sqrt(v.coords[0] * v.coords[0] + v.coords[1] * v.coords[1] +
                   v.coords[2] * v.coords[2]);
}

// Broadcast uses a ~0 yaw (identity cameraNodeOrientation), where the transform
// must be an exact identity so existing Broadcast controls are unchanged.
TEST(CameraRelativeDirection, BroadcastYawIsIdentity) {
  Quaternion broadcastYaw = YawAboutZ(0.0f);

  ExpectVectorNear(CameraRelativeDirection(Vector3(1, 0, 0), broadcastYaw), Vector3(1, 0, 0));
  ExpectVectorNear(CameraRelativeDirection(Vector3(-1, 0, 0), broadcastYaw), Vector3(-1, 0, 0));
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, 1, 0), broadcastYaw), Vector3(0, 1, 0));
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, -1, 0), broadcastYaw), Vector3(0, -1, 0));

  // Arbitrary analog direction round-trips unchanged.
  Vector3 analog(0.42f, -0.71f, 0);
  ExpectVectorNear(CameraRelativeDirection(analog, broadcastYaw), analog);
}

// Vertical looks along +X (yaw = -pi/2). Screen-up must map to world +X (toward
// the far/top goal) and screen-right to world -Y (the camera's right).
TEST(CameraRelativeDirection, VerticalMapsCardinalDirectionsToScreenDirections) {
  Quaternion verticalYaw = YawAboutZ(-0.5f * kPi);

  // Up -> toward the far (top) goal at +X.
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, 1, 0), verticalYaw), Vector3(1, 0, 0));
  // Down -> toward the near (bottom) goal at -X.
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, -1, 0), verticalYaw), Vector3(-1, 0, 0));
  // Right -> screen-right, which is world -Y for a camera looking along +X.
  ExpectVectorNear(CameraRelativeDirection(Vector3(1, 0, 0), verticalYaw), Vector3(0, -1, 0));
  // Left -> world +Y.
  ExpectVectorNear(CameraRelativeDirection(Vector3(-1, 0, 0), verticalYaw), Vector3(0, 1, 0));
}

// The four diagonal (normalized) directions transform to the expected world
// diagonals, confirming consistent screen-relative steering.
TEST(CameraRelativeDirection, VerticalMapsDiagonalsCorrectly) {
  Quaternion verticalYaw = YawAboutZ(-0.5f * kPi);
  const float invSqrt2 = 1.0f / std::sqrt(2.0f);

  // Up+Right -> +X plus -Y.
  ExpectVectorNear(CameraRelativeDirection(Vector3(invSqrt2, invSqrt2, 0), verticalYaw),
                   Vector3(invSqrt2, -invSqrt2, 0));
  // Up+Left -> +X plus +Y.
  ExpectVectorNear(CameraRelativeDirection(Vector3(-invSqrt2, invSqrt2, 0), verticalYaw),
                   Vector3(invSqrt2, invSqrt2, 0));
  // Down+Right -> -X plus -Y.
  ExpectVectorNear(CameraRelativeDirection(Vector3(invSqrt2, -invSqrt2, 0), verticalYaw),
                   Vector3(-invSqrt2, -invSqrt2, 0));
  // Down+Left -> -X plus +Y.
  ExpectVectorNear(CameraRelativeDirection(Vector3(-invSqrt2, -invSqrt2, 0), verticalYaw),
                   Vector3(-invSqrt2, invSqrt2, 0));
}

// A pure rotation preserves magnitude: analog magnitude, dead zones and diagonal
// normalization all run on the device vector before this transform, so they must
// be unaffected.
TEST(CameraRelativeDirection, PreservesMagnitude) {
  Quaternion verticalYaw = YawAboutZ(-0.5f * kPi);

  const Vector3 analog(0.63f, -0.48f, 0);
  float inLen = Length(analog);
  Vector3 out = CameraRelativeDirection(analog, verticalYaw);
  EXPECT_NEAR(Length(out), inLen, kEpsilon);

  // Unit diagonals keep unit length (no diagonal speed-up).
  const float invSqrt2 = 1.0f / std::sqrt(2.0f);
  Vector3 diag = CameraRelativeDirection(Vector3(invSqrt2, invSqrt2, 0), verticalYaw);
  EXPECT_NEAR(Length(diag), 1.0f, kEpsilon);

  // Magnitude is preserved across every cardinal and the full circle.
  for (int i = 0; i < 360; i += 15) {
    float a = i * kPi / 180.0f;
    Vector3 dir(std::cos(a), std::sin(a), 0);
    EXPECT_NEAR(Length(CameraRelativeDirection(dir, verticalYaw)), 1.0f, kEpsilon);
  }
}

// An arbitrary (non-cardinal) analog direction maps to the same angle in the
// camera's screen frame, i.e. the transform is a consistent rotation.
TEST(CameraRelativeDirection, MapsArbitraryAnalogDirection) {
  Quaternion verticalYaw = YawAboutZ(-0.5f * kPi);

  // 45 degrees between up and right on screen -> 45 degrees between +X and -Y.
  const float invSqrt2 = 1.0f / std::sqrt(2.0f);
  ExpectVectorNear(CameraRelativeDirection(Vector3(invSqrt2, invSqrt2, 0), verticalYaw),
                   Vector3(invSqrt2, -invSqrt2, 0));

  // A mostly-up, slightly-right analog push points mostly toward +X with a small -Y.
  Vector3 push(0.3f, 0.9f, 0);
  Vector3 out = CameraRelativeDirection(push, verticalYaw);
  EXPECT_GT(out.coords[0], 0.0f);   // dominant +X (up on screen)
  EXPECT_LT(out.coords[1], 0.0f);   // slight -Y (right on screen)
  EXPECT_NEAR(Length(out), Length(push), kEpsilon);
}

// The mapping is derived from the live camera yaw, not a hard-coded axis swap:
// viewing from the opposite end (yaw = +pi/2, looking along -X) flips the
// controls consistently so they still match the screen.
TEST(CameraRelativeDirection, OppositeEndFlipsConsistently) {
  Quaternion oppositeYaw = YawAboutZ(0.5f * kPi);

  // forward = (-1, 0), right = (0, 1).
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, 1, 0), oppositeYaw), Vector3(-1, 0, 0));
  ExpectVectorNear(CameraRelativeDirection(Vector3(1, 0, 0), oppositeYaw), Vector3(0, 1, 0));
}

// A zero (idle) device direction stays zero after the transform, so idle-input
// fallbacks (which key off a zero/short vector) behave as before.
TEST(CameraRelativeDirection, ZeroInputStaysZero) {
  Quaternion verticalYaw = YawAboutZ(-0.5f * kPi);
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, 0, 0), verticalYaw), Vector3(0, 0, 0));
}

// The transform is a genuine rotation (not a hidden identity/no-op): applying it
// to the camera's own forward basis returns that same world forward. This also
// documents why a single application at the input source is sufficient — the
// downstream pass/shot/switch logic consumes the already-world-space result and
// must not re-transform it.
TEST(CameraRelativeDirection, CameraForwardRoundTrips) {
  Quaternion verticalYaw = YawAboutZ(-0.5f * kPi);
  Vector3 forward = verticalYaw * Vector3(0, 1, 0);
  forward.coords[2] = 0;
  forward.Normalize();
  // Pushing "up" on the stick moves along the camera's world forward.
  ExpectVectorNear(CameraRelativeDirection(Vector3(0, 1, 0), verticalYaw), forward);
}

// The stored-mode sanitizer: only a recognized Vertical value selects Vertical;
// everything else (including garbage) safely falls back to Broadcast. The three
// defined modes are Broadcast (0), Vertical (1) and Player (2).
TEST(CameraPerspective, SanitizeFallsBackToBroadcast) {
  using blunted::e_CameraPerspective_Broadcast;
  using blunted::e_CameraPerspective_Player;
  using blunted::e_CameraPerspective_Vertical;
  using blunted::SanitizeCameraPerspective;

  EXPECT_EQ(SanitizeCameraPerspective(0), e_CameraPerspective_Broadcast);
  EXPECT_EQ(SanitizeCameraPerspective(1), e_CameraPerspective_Vertical);
  EXPECT_EQ(SanitizeCameraPerspective(2), e_CameraPerspective_Player);
  EXPECT_EQ(SanitizeCameraPerspective(3), e_CameraPerspective_Broadcast);
  EXPECT_EQ(SanitizeCameraPerspective(-1), e_CameraPerspective_Broadcast);
  EXPECT_EQ(SanitizeCameraPerspective(99), e_CameraPerspective_Broadcast);
}

}  // namespace
