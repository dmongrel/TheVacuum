// Asteroids falling into the whirlpool.
//
// Now and then an asteroid comes in from behind the camera, tumbling, and falls on an arc toward
// a point on the whirlpool: most land on an arm, some drop into the throat. On the way down it
// heats up, glowing orange to yellow on the side it travels toward, with a trail of sparks. Just
// before it lands it breaks up: first it turns blocky, as if seen through ever coarser voxels;
// then the voxels come apart into particles. The particles stream on to the landing point and
// join the swirl there, shearing away into an arm or whipping round and down the throat.
//
// Like the whirlpool, everything is a function of the time alone. The schedule of flights is
// drawn from a hash of the time slot, so any moment can be shown without running up to it, every
// window shows the same rocks, and a capture at a given time is always the same picture.
#pragma once

#include "sim/camera.h"

#include <cstdint>
#include <vector>

namespace sim {

// One asteroid's whole flight, fixed when it is scheduled.
struct Flight {
    double        start   = 0.0;  // seconds: when it sets off, behind the camera
    double        flight  = 0.0;  // seconds from setting off to landing
    Vec3          from;           // where it sets off
    Vec3          bend;           // the arc's control point (a quadratic Bezier)
    Vec3          to;             // where it lands, on the whirlpool's surface
    float         radius  = 0.0f; // world units; most are small, now and then a big one
    bool          throat  = false;  // falls into the throat rather than onto an arm
    std::uint32_t seed    = 0;    // its shape, colour and spin
    Vec3          axis;           // spin axis (unit)
    float         spin    = 0.0f; // rad/s
    float         phase   = 0.0f; // spin angle at setting off
};

// Phases, as shares of the flight.
constexpr float kHeatFrom     = 0.55f;   // starts to glow
constexpr float kPixelFrom    = 0.86f;   // starts to turn blocky
constexpr float kBreakup      = 0.935f;  // comes apart into particles
constexpr float kDebrisLinger = 5.5f;    // seconds the particles last after landing
// A rock never comes nearer the camera than this many radii, plus half a unit, before it breaks up.
constexpr float kCameraClearance = 2.6f;

// Where a flight is at a moment.
struct RockState {
    Vec3  position;
    Vec3  velocity;      // world units per second
    float rotation[4];   // quaternion (x, y, z, w), local to world
    float heat  = 0.0f;  // 0 cold .. 1 white-hot
    float cell  = 0.0f;  // voxel size in rock radii; 0 while it is still smooth
    float solid = 1.0f;  // how much of the solid rock is left (1 .. 0 at the breakup)
    float size  = 0.0f;  // its radius now: it shrinks as it falls, so the whirlpool reads as vast
};

// Seconds since setting off, as a share of the flight; may be outside 0..1.
float FlightProgress(const Flight& f, double seconds);
RockState SampleFlight(const Flight& f, double seconds);
double BreakupTime(const Flight& f);
double LandingTime(const Flight& f);

// The flights that are on screen at `seconds`: in the air, breaking up, or still settling into
// the swirl. Ordered by start time.
std::vector<Flight> FlightsAt(double seconds);

// Every flight that sets off in [from, to), for tests.
std::vector<Flight> FlightsStarting(double from, double to);

}  // namespace sim
