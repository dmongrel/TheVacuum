#include "sim/camera.h"

#include <cmath>

namespace sim {
namespace {

constexpr double kTwoPi = 6.283185307179586;

Vec3 Sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 Normalize(Vec3 v) {
    const float n = std::sqrt(Dot(v, v));
    return {v.x / n, v.y / n, v.z / n};
}

double Clamp(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }

// A smooth wave in [0, 1] built from two unrelated periods, so it never settles into a pattern.
double Wander(double seconds, double p1, double p2, double phase) {
    const double a = std::sin(kTwoPi * seconds / p1 + phase);
    const double b = std::sin(kTwoPi * seconds / p2 + 2.0 * phase + 1.3);
    return 0.5 + 0.5 * (0.7 * a + 0.3 * b);
}

}  // namespace

CameraPose OrbitCamera(double seconds) {
    // Clockwise, against the whirlpool's counter-clockwise turn, once every five minutes, so the
    // swirl always sweeps past the viewer the way it turns, never backwards.
    const double azimuth = 0.6 - kTwoPi * seconds / 300.0;

    // Height: mostly a raking view across the swirl, now and then climbing to 45 degrees to look
    // down into the vortex at a slant.
    const double h         = Wander(seconds, 190.0, 77.0, 0.4);
    const double elevation = kMinElevationDegrees + (kMaxElevationDegrees - kMinElevationDegrees) * h * h;
    // Distance: from close over the swirl to a medium view. Seen low, the whirlpool is foreshortened
    // into a thin band, so the camera may pull back only as far as its height allows: 17 at the
    // lowest, 26 at 45 degrees. Even at its farthest, with the 46-degree lens, the whirlpool fills
    // the screen or runs off its edges.
    const double d        = Wander(seconds, 250.0, 101.0, 2.1);
    const double reach    = 0.47 + 0.53 * h * h;  // 0.47 at the lowest elevation, 1 at the highest
    const double distance = 9.0 + 17.0 * reach * d * d;

    const double el = Clamp(elevation, kMinElevationDegrees, kMaxElevationDegrees) * kTwoPi / 360.0;

    CameraPose pose;
    pose.eye = {static_cast<float>(distance * std::cos(el) * std::cos(azimuth)),
                static_cast<float>(distance * std::cos(el) * std::sin(azimuth)),
                static_cast<float>(distance * std::sin(el))};
    // A slow wander of the aim point keeps the vortex from being pinned to the middle of the
    // screen; at the top of the climb, the aim settles on the mouth of the throat.
    const double wander = 2.5 * (1.0 - h);
    pose.target = {static_cast<float>(wander * std::sin(kTwoPi * seconds / 140.0)),
                   static_cast<float>(wander * std::cos(kTwoPi * seconds / 190.0)), -0.4f};

    // Bank: roll the level "up" about the line of sight, drifting slowly between the limits.
    const double bank = kMaxBankDegrees * (2.0 * Wander(seconds, 67.0, 29.0, 1.7) - 1.0);
    const double b    = bank * kTwoPi / 360.0;
    const Vec3   f    = Normalize(Sub(pose.target, pose.eye));
    const Vec3   s    = Normalize(Cross(f, Vec3{0.0f, 0.0f, 1.0f}));
    const Vec3   u    = Cross(s, f);
    const float  c = static_cast<float>(std::cos(b)), sn = static_cast<float>(std::sin(b));
    pose.up          = {u.x * c + s.x * sn, u.y * c + s.y * sn, u.z * c + s.z * sn};
    pose.bankDegrees = static_cast<float>(bank);
    return pose;
}

Mat4 LookAt(const CameraPose& pose) {
    const Vec3 f = Normalize(Sub(pose.target, pose.eye));
    const Vec3 s = Normalize(Cross(f, pose.up));
    const Vec3 u = Cross(s, f);

    Mat4 r;
    r.m[0]  = s.x;
    r.m[4]  = s.y;
    r.m[8]  = s.z;
    r.m[1]  = u.x;
    r.m[5]  = u.y;
    r.m[9]  = u.z;
    r.m[2]  = -f.x;
    r.m[6]  = -f.y;
    r.m[10] = -f.z;
    r.m[12] = -Dot(s, pose.eye);
    r.m[13] = -Dot(u, pose.eye);
    r.m[14] = Dot(f, pose.eye);
    r.m[15] = 1.0f;
    return r;
}

Mat4 Perspective(float fovY, float aspect, float zNear, float zFar) {
    // Right-handed view space looking down -z, Vulkan clip space: y down, depth 0..1.
    const float f = 1.0f / std::tan(fovY * 0.5f);
    Mat4        p;
    p.m[0]  = f / aspect;
    p.m[5]  = -f;
    p.m[10] = zFar / (zNear - zFar);
    p.m[11] = -1.0f;
    p.m[14] = zNear * zFar / (zNear - zFar);
    return p;
}

Mat4 Multiply(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            r.m[col * 4 + row] = sum;
        }
    }
    return r;
}

Mat4 Inverse(const Mat4& in) {
    // Cofactor expansion; the matrices here are well conditioned.
    const float* m = in.m;
    float        inv[16];
    inv[0]  = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4]  = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8]  = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1]  = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5]  = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9]  = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2]  = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6]  = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3]  = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7]  = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    Mat4        r;
    if (det == 0.0f) return r;
    for (int i = 0; i < 16; ++i) r.m[i] = inv[i] / det;
    return r;
}

}  // namespace sim
