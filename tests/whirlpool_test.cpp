// Checks the claims the look depends on:
//  - the camera never goes below the whirlpool, or low enough to see under the mouth of the vortex,
//    and banks no more than 15 degrees;
//  - every particle's life starts at the outer edge, passes the lip, and ends at the bottom of the
//    throat, always moving inward and always turning counter-clockwise;
//  - the swirl turns the opposite way to the camera's orbit, so it never looks to run backwards.
//  - asteroids set off behind the camera, stay above the surface and clear of the lens, and land
//    in view, on an arm or in the throat.

#include "sim/asteroids.h"
#include "sim/camera.h"
#include "sim/whirlpool.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

}  // namespace

int main() {
    using namespace sim;
    const Whirlpool& w = TheWhirlpool();

    // The camera, sampled every quarter second over two hours.
    double minElevation = 90.0, maxElevation = 0.0, minDistance = 1e9, maxDistance = 0.0, maxBank = 0.0;
    for (double t = 0.0; t < 7200.0; t += 0.25) {
        const CameraPose p = OrbitCamera(t);
        const double     d = std::sqrt(p.eye.x * p.eye.x + p.eye.y * p.eye.y + p.eye.z * p.eye.z);
        const double     e = std::asin(p.eye.z / d) * 180.0 / 3.141592653589793;
        minElevation = std::fmin(minElevation, e);
        maxElevation = std::fmax(maxElevation, e);
        minDistance  = std::fmin(minDistance, d);
        maxDistance  = std::fmax(maxDistance, d);
        maxBank      = std::fmax(maxBank, std::fabs(p.bankDegrees));
    }
    std::printf("      camera elevation %.1f..%.1f deg, distance %.1f..%.1f\n", minElevation, maxElevation,
                minDistance, maxDistance);
    Check(minElevation >= kMinElevationDegrees - 0.01, "the camera stays above the whirlpool's plane");
    Check(maxElevation > 40.0, "the camera climbs high enough to look down into the vortex");
    Check(maxElevation <= 45.0 + 1e-3, "the camera never climbs above 45 degrees");
    Check(minDistance < 10.0 && maxDistance > 22.0, "the camera comes close and pulls back to a medium view");
    // With the 46-degree lens, a view from 30 spans +/-12.7 at the target: about the
    // reach of the swirl's glow. Any farther and the whirlpool would sit inside the frame.
    Check(maxDistance < 30.0, "the camera stays close enough that the whirlpool fills the screen");
    std::printf("      bank up to %.1f deg\n", maxBank);
    Check(maxBank <= kMaxBankDegrees + 1e-3 && maxBank > 12.0, "the camera banks, within 15 degrees");

    // A particle's life.
    const float life = Lifetime(w);
    const float lip  = LipAge(w);
    std::printf("      lifetime %.1f s, edge to lip %.1f s\n", life, lip);
    const Polar birth = ParticleAt(w, 0, 0.0f, 0.0f, 0.0f);
    const Polar atLip = ParticleAt(w, 0, 0.0f, lip, 0.0f);
    const Polar death = ParticleAt(w, 0, 0.0f, life, 0.0f);
    Check(std::fabs(birth.r - w.rOut) < 1e-3f, "a particle is born at the outer edge");
    Check(std::fabs(atLip.r - w.rHub) < 1e-3f, "it reaches the lip of the vortex");
    Check(std::fabs(death.r - w.rEnd) < 1e-3f && death.z < -5.0f, "its life ends deep in the throat");

    bool inward = true, ccw = true, down = true;
    Polar prev = birth;
    for (float age = 0.05f; age <= life; age += 0.05f) {
        const Polar p = ParticleAt(w, 0, 0.0f, age, 0.0f);
        inward = inward && p.r < prev.r;
        ccw    = ccw && p.theta > prev.theta;
        down   = down && p.z <= prev.z;
        prev   = p;
    }
    Check(inward, "it always moves inward");
    Check(ccw, "it always turns counter-clockwise");
    Check(down, "it never rises");

    // Twice The Milky Way's turn at the same radius (0.0596 rad/s at 8 kpc), within 10%.
    const float omega8 = AngularSpeed(w, 8.0f);
    std::printf("      angular speed at r = 8: %.3f rad/s\n", omega8);
    Check(std::fabs(omega8 / (2.0f * 0.0596f) - 1.0f) < 0.10f, "the swirl turns about twice as fast as The Milky Way");

    // The camera's azimuth runs clockwise.
    const CameraPose a = OrbitCamera(0.0), b = OrbitCamera(1.0);
    const float      turn = std::atan2(b.eye.y, b.eye.x) - std::atan2(a.eye.y, a.eye.x);
    Check(turn < 0.0f, "the camera orbits against the swirl");

    // Asteroids, over two hours.
    const std::vector<Flight> flights = FlightsStarting(0.0, 7200.0);
    int   throat = 0, big = 0, behind = 0, landed = 0, above = 0, clear = 0, inView = 0;
    float closest = 1e9f, closestAt = 0.0f, closestRadius = 0.0f;
    for (const Flight& f : flights) {
        throat += f.throat;
        big += f.radius > 0.4f;

        const CameraPose cam = OrbitCamera(f.start);
        const Vec3 fwd = {cam.target.x - cam.eye.x, cam.target.y - cam.eye.y, cam.target.z - cam.eye.z};
        const Vec3 off = {f.from.x - cam.eye.x, f.from.y - cam.eye.y, f.from.z - cam.eye.z};
        behind += off.x * fwd.x + off.y * fwd.y + off.z * fwd.z < 0.0f;

        const float rTo = std::hypot(f.to.x, f.to.y);
        const bool  onSurface = std::fabs(f.to.z - SurfaceHeight(w, rTo)) < 1e-3f;
        landed += onSurface && (f.throat ? rTo < w.rHub : rTo > 1.8f * w.rHub && rTo < 0.75f * w.rOut);

        // Above the surface and clear of the camera all the way to the breakup.
        bool ok = true, apart = true;
        for (double t = f.start; t <= BreakupTime(f); t += 0.05) {
            const RockState s = SampleFlight(f, t);
            const float     r = std::hypot(s.position.x, s.position.y);
            ok = ok && s.position.z > SurfaceHeight(w, r) + 0.5f * f.radius;
            const CameraPose c = OrbitCamera(t);
            const float d = std::sqrt((s.position.x - c.eye.x) * (s.position.x - c.eye.x) +
                                      (s.position.y - c.eye.y) * (s.position.y - c.eye.y) +
                                      (s.position.z - c.eye.z) * (s.position.z - c.eye.z));
            const float margin = d - (kCameraClearance * f.radius + 0.5f);
            if (margin < closest) {
                closest      = margin;
                closestAt    = FlightProgress(f, t);
                closestRadius = f.radius;
            }
            apart = apart && margin > 0.0f;
        }
        above += ok;
        clear += apart;

        // Where it lands is in view when it lands.
        const CameraPose l  = OrbitCamera(LandingTime(f));
        const Vec3       lf = {l.target.x - l.eye.x, l.target.y - l.eye.y, l.target.z - l.eye.z};
        const Vec3       lp = {f.to.x - l.eye.x, f.to.y - l.eye.y, f.to.z - l.eye.z};
        const float cosine = (lf.x * lp.x + lf.y * lp.y + lf.z * lp.z) /
                             std::sqrt((lf.x * lf.x + lf.y * lf.y + lf.z * lf.z) * (lp.x * lp.x + lp.y * lp.y + lp.z * lp.z));
        inView += cosine > 0.85f;
    }
    const int n = static_cast<int>(flights.size());
    std::printf("      %d asteroids in two hours (%.1f a minute), %d into the throat, %d big\n", n, n / 120.0, throat,
                big);
    std::printf("      closest to the camera: %.2f past the limit, %.0f%% into the flight, radius %.2f; %d too close\n",
                closest, 100.0f * closestAt, closestRadius, n - clear);
    Check(n > 120 * 2 && n < 120 * 6, "an asteroid falls every 10 to 30 seconds");
    Check(throat > n / 5 && throat < n * 2 / 5, "about a third of them fall into the throat");
    Check(big > n / 20 && big < n / 5, "now and then a big one");
    Check(behind == n, "each sets off from behind the camera");
    Check(landed == n, "each lands on the surface: on an arm, or in the throat");
    Check(above == n, "each stays above the surface until it breaks up");
    Check(clear == n, "none comes too close to the camera");
    Check(inView > n * 9 / 10, "nearly all land in view");
    const std::vector<Flight> soon = FlightsStarting(0.0, 120.0);
    for (const Flight& f : soon) {
        std::printf("      flight at %.1f s for %.1f s, radius %.2f, %s\n", f.start, f.flight, f.radius,
                    f.throat ? "into the throat" : "onto an arm");
    }

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
