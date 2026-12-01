#include "sim/asteroids.h"

#include "sim/whirlpool.h"

#include <algorithm>
#include <cmath>

namespace sim {
namespace {

constexpr double kTwoPi = 6.283185307179586;

// Time is cut into slots; each slot holds zero, one or two flights, drawn from a hash of its
// index. On average a rock every 17 s or so.
constexpr double kSlot        = 16.0;
constexpr double kLongestLife = 11.0 + kDebrisLinger + 0.5;  // longest flight plus the debris, seconds

Vec3  Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3  Sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3  Scale(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3  Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
Vec3  Normalize(Vec3 a) { return Scale(a, 1.0f / Length(a)); }

float Smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A small deterministic stream of random numbers (splitmix64).
struct Draw {
    std::uint64_t state;
    std::uint64_t Bits() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float Uniform() { return static_cast<float>(Bits() >> 40) / 16777216.0f; }
    float Range(float a, float b) { return a + (b - a) * Uniform(); }
};

struct Basis {
    Vec3 eye, forward, right, up;
};

Basis CameraBasis(double seconds) {
    const CameraPose p = OrbitCamera(seconds);
    Basis            b;
    b.eye     = p.eye;
    b.forward = Normalize(Sub(p.target, p.eye));
    b.right   = Normalize(Cross(b.forward, Vec3{0.0f, 0.0f, 1.0f}));
    b.up      = Cross(b.right, b.forward);
    return b;
}

Vec3 OnSurface(const Whirlpool& w, float r, float theta) {
    return {r * std::cos(theta), r * std::sin(theta), SurfaceHeight(w, r)};
}

// The centre line of an arm at radius r, at time `seconds`: where the whirlpool's particles born
// on that arm have got to.
float ArmAngle(const Whirlpool& w, int arm, float r, double seconds) {
    const float age     = (std::pow(w.rOut, 1.5f) - std::pow(r, 1.5f)) / w.inflow;
    const float pattern = static_cast<float>(std::fmod(PatternSpeed(w) * seconds, kTwoPi));
    return ParticleAt(w, arm, 0.0f, age, pattern).theta;
}

// Whether the rock keeps its distance from the camera until it breaks up: far enough that the
// quad it is drawn on never reaches the lens.
bool ClearOfCamera(const Flight& f) {
    for (double t = f.start; t <= BreakupTime(f); t += 0.05) {
        const Vec3 gap = Sub(SampleFlight(f, t).position, OrbitCamera(t).eye);
        if (Length(gap) < kCameraClearance * f.radius + 0.5f) return false;
    }
    return true;
}

Flight MakeFlight(double start, Draw& d) {
    const Whirlpool& w = TheWhirlpool();
    Flight           f;
    f.start  = start;
    f.flight = d.Range(7.5f, 11.0f);
    const bool big = d.Uniform() < 0.12f;
    const float s  = d.Uniform();
    f.radius = big ? d.Range(0.45f, 0.7f) : 0.07f + 0.13f * s * s;
    f.throat = d.Uniform() < 0.3f;
    f.seed   = static_cast<std::uint32_t>(d.Bits() >> 32);

    // Where it lands, chosen to be in view when it does.
    const double landing = start + f.flight;
    const Basis  then    = CameraBasis(landing);
    if (f.throat) {
        // The far wall of the throat, as seen from the camera: the near wall is hidden by the lip.
        const float facing = std::atan2(then.eye.y, then.eye.x) + static_cast<float>(kTwoPi / 2.0);
        f.to = OnSurface(w, 0.6f * w.rHub, facing + d.Range(-0.8f, 0.8f));
    } else {
        // Onto an arm: of a few candidate spots, the one most squarely in front of the camera.
        float best = -2.0f;
        for (int i = 0; i < 8; ++i) {
            const int   arm   = static_cast<int>(d.Uniform() * kArmCount) % kArmCount;
            const float r     = d.Range(4.0f, 11.0f);
            const float theta = ArmAngle(w, arm, r, landing) + d.Range(-0.12f, 0.12f);
            const Vec3  p     = OnSurface(w, r, theta);
            const float score = Dot(Normalize(Sub(p, then.eye)), then.forward);
            if (score > best) {
                best = score;
                f.to = p;
            }
        }
    }

    // It sets off behind the camera and off to one side, so it sweeps past into view. A big rock
    // passes farther off, so it never fills the lens. The camera drifts during the flight, so if
    // the arc would bring the two too close, it sets off wider and higher, and tries again.
    const Basis cam  = CameraBasis(start);
    float       side = (d.Uniform() < 0.5f ? -1.0f : 1.0f) * (2.0f + 1.5f * d.Uniform() + (big ? 2.8f : 0.0f));
    const float back = d.Range(1.5f, 3.5f);
    float       lift = d.Range(-0.6f, 0.4f) + (big ? 0.8f : 0.0f);
    for (int attempt = 0; attempt < 6; ++attempt) {
        f.from = Add(Add(Sub(cam.eye, Scale(cam.forward, back)), Scale(cam.right, side)), Scale(cam.up, lift));

        // The arc: onto an arm, a shallow fall; into the throat, a plunge, so it drops into the
        // mouth from above rather than skimming over the lip.
        const float span = Length(Sub(f.to, f.from));
        if (f.throat) {
            f.bend = {0.75f * f.to.x + 0.25f * f.from.x, 0.75f * f.to.y + 0.25f * f.from.y,
                      0.35f * f.to.z + 0.65f * f.from.z};
        } else {
            f.bend = Add(Scale(Add(f.from, f.to), 0.5f), Vec3{0.0f, 0.0f, 0.08f * span});
        }
        if (ClearOfCamera(f)) break;
        side *= 1.4f;
        lift += 0.5f;
    }

    // A tumble about a random axis: small rocks spin quickly, big ones slowly.
    const float z   = d.Range(-1.0f, 1.0f);
    const float a   = d.Range(0.0f, static_cast<float>(kTwoPi));
    const float rxy = std::sqrt(1.0f - z * z);
    f.axis  = {rxy * std::cos(a), rxy * std::sin(a), z};
    f.spin  = big ? d.Range(0.15f, 0.5f) : d.Range(0.5f, 1.8f);
    f.phase = d.Range(0.0f, static_cast<float>(kTwoPi));
    return f;
}

std::vector<Flight> SlotFlights(std::int64_t slot) {
    Draw d{static_cast<std::uint64_t>(slot) * 0xD1B54A32D192ED03ull + 0x5EEDull};
    d.Bits();
    const float  u     = d.Uniform();
    const int    count = u < 0.3f ? 0 : (u < 0.8f ? 1 : 2);
    const double base  = static_cast<double>(slot) * kSlot;
    std::vector<Flight> out;
    for (int i = 0; i < count; ++i) out.push_back(MakeFlight(base + d.Range(0.0f, static_cast<float>(kSlot - 1.0)), d));
    return out;
}

// Progress along the arc for a share of the flight: falling, so it speeds up as it goes.
float Ease(float t) { return 0.35f * t + 0.65f * t * t; }
float EaseRate(float t) { return 0.35f + 1.3f * t; }

}  // namespace

float FlightProgress(const Flight& f, double seconds) {
    return static_cast<float>((seconds - f.start) / f.flight);
}

double BreakupTime(const Flight& f) { return f.start + kBreakup * f.flight; }
double LandingTime(const Flight& f) { return f.start + f.flight; }

RockState SampleFlight(const Flight& f, double seconds) {
    const float t = std::clamp(FlightProgress(f, seconds), 0.0f, 1.0f);
    const float s = Ease(t);

    RockState r;
    const float a = (1.0f - s) * (1.0f - s), b = 2.0f * (1.0f - s) * s, c = s * s;
    r.position = Add(Add(Scale(f.from, a), Scale(f.bend, b)), Scale(f.to, c));
    const Vec3 tangent = Add(Scale(Sub(f.bend, f.from), 2.0f * (1.0f - s)), Scale(Sub(f.to, f.bend), 2.0f * s));
    r.velocity = Scale(tangent, EaseRate(t) / static_cast<float>(f.flight));

    const float angle = f.phase + f.spin * static_cast<float>(seconds - f.start);
    const float h     = std::sin(0.5f * angle);
    r.rotation[0] = f.axis.x * h;
    r.rotation[1] = f.axis.y * h;
    r.rotation[2] = f.axis.z * h;
    r.rotation[3] = std::cos(0.5f * angle);

    r.heat  = Smoothstep(kHeatFrom, 0.92f, t);
    r.cell  = t < kPixelFrom ? 0.0f : 0.07f + 0.25f * Smoothstep(kPixelFrom, kBreakup, t);
    r.solid = 1.0f - Smoothstep(kBreakup - 0.01f, kBreakup + 0.02f, t);
    // Shrinking as it nears the whirlpool, to a third of its size by the time it lands, so the
    // surface it falls toward seems much farther off and much larger than it is.
    r.size = f.radius * (1.0f - 0.65f * Smoothstep(0.15f, 1.0f, t));
    return r;
}

std::vector<Flight> FlightsStarting(double from, double to) {
    std::vector<Flight> out;
    const auto first = static_cast<std::int64_t>(std::floor(from / kSlot));
    const auto last  = static_cast<std::int64_t>(std::floor(to / kSlot));
    for (std::int64_t slot = first; slot <= last; ++slot) {
        for (const Flight& f : SlotFlights(slot)) {
            if (f.start >= from && f.start < to) out.push_back(f);
        }
    }
    std::sort(out.begin(), out.end(), [](const Flight& a, const Flight& b) { return a.start < b.start; });
    return out;
}

std::vector<Flight> FlightsAt(double seconds) {
    std::vector<Flight> out;
    for (const Flight& f : FlightsStarting(seconds - kLongestLife, seconds + 1e-9)) {
        if (seconds < LandingTime(f) + kDebrisLinger) out.push_back(f);
    }
    return out;
}

}  // namespace sim
