#ifndef _HPP_ONTHEPITCH_CAMERAPERSPECTIVE
#define _HPP_ONTHEPITCH_CAMERAPERSPECTIVE

#include "base/math/quaternion.hpp"
#include "base/math/vector3.hpp"

namespace blunted {

// Gameplay camera perspectives. Broadcast is the historical side-on view and
// the default; Vertical looks along the pitch length (one goal at the top of
// the screen, the other at the bottom).
enum e_CameraPerspective {
  e_CameraPerspective_Broadcast = 0,
  e_CameraPerspective_Vertical = 1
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
  return e_CameraPerspective_Broadcast;
}

}  // namespace blunted

#endif
