// The whirlpool: its shape, how it turns, and the particles that make it up.
//
// Frame: arbitrary units, the whirlpool's axis on z, its surface in (roughly) the xy plane, the
// camera always above it (+z). Seen from above it turns counter-clockwise, so angles increase with
// time.
//
// Every particle lives the same life, offset in time. It is born at the outer end of an arm, where
// the swirl begins, and spirals in: r^1.5 falls linearly with age, and it orbits at
// omega = C / r^1.5. So the closer in, the faster it turns and the faster it falls. Its angle is then
// a logarithm of its radius, and the particles born at one point lie along a logarithmic spiral: the
// arms are made by the flow itself. Inside the hub radius the surface plunges into the vortex, and
// the particle's life ends at the bottom of the throat.
//
// Everything is a closed-form function of time, so the GPU places every particle each frame from
// these numbers alone and the CPU builds the particle list once.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace sim {

constexpr float kPi = 3.14159265358979f;

constexpr int kArmCount = 3;

struct Whirlpool {
    float rOut = 16.0f;  // where particles are born: the outer end of the swirl
    float rHub = 2.0f;   // the lip of the vortex
    float rEnd = 0.42f;  // the bottom of the throat, where each life ends

    // Angular speed C / r^1.5, rad/s. At r = 8 this is 0.12 rad/s, about twice The Milky Way's
    // rotation at the same radius; the lip turns once in 6.6 s, the throat several times a second.
    float spin = 2.7f;
    // How fast r^1.5 falls, per second. Sets both the time from birth to the lip (about 76 s)
    // and how tightly the arms wind (nearly a turn and a half from the edge to the lip).
    float inflow = 0.8f;
    // The arms' birth points turn at this fraction of the outer edge's angular speed.
    float patternFraction = 0.5f;

    // Surface height z = -depth * (1 / r^2 - 1 / rOut^2): flat outside, a dish toward the hub, then
    // the throat. At the lip it is -0.4; at the bottom, about -9.
    float depth = 1.6f;

    float armSpread = 0.22f;  // Gaussian sigma of a particle's angle about its arm, radians

    std::array<float, kArmCount> armAngle{0.0f, 2.2f, 4.15f};  // birth angles at t = 0
    std::array<float, kArmCount> armWeight{1.0f, 0.8f, 0.6f};  // share of the arm particles
};

const Whirlpool& TheWhirlpool();

float AngularSpeed(const Whirlpool& w, float r);  // rad/s, counter-clockwise
float PatternSpeed(const Whirlpool& w);           // rad/s of the arms' birth points
float SurfaceHeight(const Whirlpool& w, float r);
float Lifetime(const Whirlpool& w);               // seconds from birth to the bottom of the throat
float LipAge(const Whirlpool& w);                 // seconds from birth to the lip

// Where a particle of the given arm and angle offset is, `age` seconds into its life, with the
// pattern turned to `patternAngle`. The same formula as shaders/stars.vert, for tests.
struct Polar {
    float r, theta, z;
};
Polar ParticleAt(const Whirlpool& w, int arm, float offset, float age, float patternAngle);

enum class Kind : std::uint32_t {
    Arm       = 0,  // the electric-blue body of the swirl
    Diffuse   = 1,  // a faint sheet between the arms, born all round the edge
    Highlight = 2,  // the bright, nearly white-blue stars
    Glow      = 3,  // glowing balls riding the arms, lilac to white-blue; c.y is the radius in world units
};

// Three vec4s for the GPU (std430):
//   a = (arm index, angle offset from the arm (rad), radial scatter (fraction), kind)
//   b = (colour rgb, luminosity)
//   c = (phase of life 0..1, sprite size, height above the surface, 0)
struct Particle {
    float a[4];
    float b[4];
    float c[4];
};
static_assert(sizeof(Particle) == 48);

struct ParticleCounts {
    std::uint32_t arm       = 560000;
    std::uint32_t diffuse   = 200000;
    std::uint32_t highlight = 26000;
    std::uint32_t glow      = 420;
};

std::vector<Particle> GenerateParticles(const Whirlpool& w, const ParticleCounts& counts, std::uint32_t seed);

}  // namespace sim
