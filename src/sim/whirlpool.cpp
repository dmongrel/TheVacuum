#include "sim/whirlpool.h"

#include <cmath>

namespace sim {
namespace {

// xoshiro128+: small, fast, and the same particles every run for a given seed.
class Rng {
public:
    explicit Rng(std::uint32_t seed) {
        std::uint64_t z = seed + 0x9E3779B97F4A7C15ull;
        for (auto& word : s_) {
            z    = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z    = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            word = static_cast<std::uint32_t>(z ^ (z >> 31));
            z   += 0x9E3779B97F4A7C15ull;
        }
    }

    float Uniform() {  // [0, 1)
        const std::uint32_t result = s_[0] + s_[3];
        const std::uint32_t t      = s_[1] << 9;
        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];
        s_[2] ^= t;
        s_[3] = (s_[3] << 11) | (s_[3] >> 21);
        return static_cast<float>(result >> 8) * (1.0f / 16777216.0f);
    }

    float Range(float lo, float hi) { return lo + (hi - lo) * Uniform(); }

    float Gaussian() {
        const float u1 = std::fmax(Uniform(), 1e-7f);
        const float u2 = Uniform();
        return std::sqrt(-2.0f * std::log(u1)) * std::cos(2.0f * kPi * u2);
    }

private:
    std::uint32_t s_[4];
};

int PickArm(const Whirlpool& w, Rng& rng) {
    float total = 0.0f;
    for (float x : w.armWeight) total += x;
    float pick = rng.Uniform() * total;
    for (int i = 0; i < kArmCount; ++i) {
        pick -= w.armWeight[i];
        if (pick < 0.0f) return i;
    }
    return kArmCount - 1;
}

void Set(float (&v)[4], float x, float y, float z, float w) {
    v[0] = x;
    v[1] = y;
    v[2] = z;
    v[3] = w;
}

}  // namespace

const Whirlpool& TheWhirlpool() {
    static const Whirlpool w;
    return w;
}

float AngularSpeed(const Whirlpool& w, float r) {
    r = std::fmax(r, 0.05f);
    return w.spin / (r * std::sqrt(r));
}

float PatternSpeed(const Whirlpool& w) { return w.patternFraction * AngularSpeed(w, w.rOut); }

float SurfaceHeight(const Whirlpool& w, float r) {
    r = std::fmax(r, 0.05f);
    if (r >= w.rOut) return 0.0f;
    return -w.depth * (1.0f / (r * r) - 1.0f / (w.rOut * w.rOut));
}

float Lifetime(const Whirlpool& w) {
    return (std::pow(w.rOut, 1.5f) - std::pow(w.rEnd, 1.5f)) / w.inflow;
}

float LipAge(const Whirlpool& w) {
    return (std::pow(w.rOut, 1.5f) - std::pow(w.rHub, 1.5f)) / w.inflow;
}

Polar ParticleAt(const Whirlpool& w, int arm, float offset, float age, float patternAngle) {
    const float u0 = std::pow(w.rOut, 1.5f);
    const float u  = std::fmax(u0 - w.inflow * age, 1e-4f);
    const float r  = std::pow(u, 2.0f / 3.0f);
    // The angle turned since birth: the integral of C / u over the fall from u0 to u.
    const float turned = w.spin / w.inflow * std::log(u0 / u);
    const float born   = w.armAngle[arm] + patternAngle - PatternSpeed(w) * age;
    return {r, born + turned + offset, SurfaceHeight(w, r)};
}

std::vector<Particle> GenerateParticles(const Whirlpool& w, const ParticleCounts& counts, std::uint32_t seed) {
    Rng                   rng(seed);
    std::vector<Particle> out;
    out.reserve(counts.arm + counts.diffuse + counts.highlight + counts.glow);

    // A deep electric blue, with a little variety toward cyan.
    auto armColour = [&](Particle& p) {
        const float v = rng.Uniform();
        Set(p.b, 0.07f + 0.10f * v, 0.30f + 0.16f * v, 1.0f, 0.0f);
    };
    // Purplish blue, for the strands.
    auto violetColour = [&](Particle& p) {
        const float v = rng.Uniform();
        Set(p.b, 0.36f + 0.14f * v, 0.20f + 0.08f * v, 1.0f, 0.0f);
    };

    // Most arm particles are scattered evenly; the rest are born in knots of a few dozen that share
    // a birth time and place, so they stream down the arm together, like the clusters strung along a
    // galaxy's arms.
    const std::uint32_t knotted = counts.arm * 2 / 5;
    for (std::uint32_t i = 0; i < counts.arm - knotted; ++i) {
        Particle p{};
        Set(p.a, static_cast<float>(PickArm(w, rng)), w.armSpread * rng.Gaussian(), 0.035f * rng.Gaussian(),
            static_cast<float>(Kind::Arm));
        armColour(p);
        p.b[3] = rng.Range(0.6f, 1.4f);
        Set(p.c, rng.Uniform(), 1.0f, std::fabs(rng.Gaussian()), 0.0f);
        out.push_back(p);
    }
    for (std::uint32_t done = 0; done < knotted;) {
        const int   arm    = PickArm(w, rng);
        const float offset = 1.2f * w.armSpread * rng.Gaussian();
        const float radial = 0.03f * rng.Gaussian();
        const float phase  = rng.Uniform();
        const float spread = rng.Range(0.006f, 0.022f);   // angular size of the knot, radians
        const float length = rng.Range(0.0008f, 0.004f);  // its extent along the arm, as a share of a life
        // Half the knots are purplish strands: longer, thinner, with more members.
        const bool          violet = rng.Uniform() < 0.5f;
        const float         stretch = violet ? 4.0f : 1.0f;
        const std::uint32_t members = (violet ? 60 : 20) + static_cast<std::uint32_t>(rng.Uniform() * 50.0f);
        for (std::uint32_t m = 0; m < members && done < knotted; ++m, ++done) {
            Particle p{};
            Set(p.a, static_cast<float>(arm), offset + spread / stretch * rng.Gaussian(),
                radial + 0.004f * rng.Gaussian(), static_cast<float>(Kind::Arm));
            if (violet) violetColour(p); else armColour(p);
            p.b[3] = rng.Range(0.8f, 1.8f);
            const float ph = phase + length * stretch * rng.Gaussian();
            Set(p.c, ph - std::floor(ph), 1.0f, std::fabs(rng.Gaussian()), 0.0f);
            out.push_back(p);
        }
    }
    for (std::uint32_t i = 0; i < counts.diffuse; ++i) {
        Particle p{};
        Set(p.a, 0.0f, rng.Range(-kPi, kPi), 0.05f * rng.Gaussian(), static_cast<float>(Kind::Diffuse));
        armColour(p);
        p.b[3] = rng.Range(0.3f, 0.8f);
        Set(p.c, rng.Uniform(), 1.0f, std::fabs(rng.Gaussian()) * 1.5f, 0.0f);
        out.push_back(p);
    }
    // The bright stars ride the arms, a little more loosely, in a near-white blue.
    for (std::uint32_t i = 0; i < counts.highlight; ++i) {
        Particle p{};
        Set(p.a, static_cast<float>(PickArm(w, rng)), 1.3f * w.armSpread * rng.Gaussian(), 0.04f * rng.Gaussian(),
            static_cast<float>(Kind::Highlight));
        const float v = rng.Uniform();
        Set(p.b, 0.62f + 0.14f * v, 0.78f + 0.10f * v, 1.0f, 0.0f);
        // Most are modest; a few are very bright.
        const float u = rng.Uniform();
        p.b[3] = 3.0f + 40.0f * u * u * u * u;
        Set(p.c, rng.Uniform(), rng.Range(1.0f, 1.6f), std::fabs(rng.Gaussian()), 0.0f);
        out.push_back(p);
    }
    // Glowing balls, here and there along the arms: most lilac, some a pale blue-white.
    for (std::uint32_t i = 0; i < counts.glow; ++i) {
        Particle p{};
        Set(p.a, static_cast<float>(PickArm(w, rng)), 1.1f * w.armSpread * rng.Gaussian(), 0.03f * rng.Gaussian(),
            static_cast<float>(Kind::Glow));
        if (rng.Uniform() < 0.7f) {
            Set(p.b, rng.Range(0.68f, 0.88f), rng.Range(0.40f, 0.52f), 1.0f, 0.0f);
        } else {
            Set(p.b, rng.Range(0.70f, 0.82f), rng.Range(0.82f, 0.92f), 1.0f, 0.0f);
        }
        p.b[3] = rng.Range(18.0f, 45.0f);
        Set(p.c, rng.Uniform(), rng.Range(0.10f, 0.24f), 0.5f + 0.5f * std::fabs(rng.Gaussian()), 0.0f);
        out.push_back(p);
    }
    return out;
}

}  // namespace sim
