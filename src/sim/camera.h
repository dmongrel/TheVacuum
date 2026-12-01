// The camera's orbit above the whirlpool, and the small vector maths the renderer needs.
#pragma once

namespace sim {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// Column-major, as GLSL expects.
struct Mat4 {
    float m[16] = {};
};

struct CameraPose {
    Vec3  eye;
    Vec3  target;
    Vec3  up;
    float bankDegrees = 0.0f;  // roll about the line of sight; already applied to `up`
};

// Where the camera is `seconds` into the run. It always stays above the whirlpool, at least
// kMinElevation over its plane, so the underside and the outside of the throat are never in view.
// Distance and height drift on unrelated periods, so the view never repeats exactly: close in over
// the swirl, out to a medium view that the whirlpool still fills, and up to 45 degrees, high enough
// to look down into the vortex at a slant but never straight down it.
constexpr double kMinElevationDegrees = 14.0;
constexpr double kMaxElevationDegrees = 45.0;  // never looking straight down
// The camera banks slowly from side to side, never more than this. A roll about the line of sight
// moves nothing in the scene, so it cannot bring the underside into view.
constexpr double kMaxBankDegrees = 15.0;
CameraPose OrbitCamera(double seconds);

Mat4 LookAt(const CameraPose& pose);
Mat4 Perspective(float verticalFovRadians, float aspect, float zNear, float zFar);  // Vulkan clip space
Mat4 Multiply(const Mat4& a, const Mat4& b);
Mat4 Inverse(const Mat4& m);

}  // namespace sim
