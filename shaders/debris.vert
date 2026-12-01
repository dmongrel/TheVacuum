#version 450
#extension GL_GOOGLE_include_directive : require

// The particles an asteroid leaves: sparks trailing behind it while it burns, and the voxels it
// breaks into. Drawn as points by stars.frag, ROCK_PARTICLES per asteroid slot.
//
// The debris starts where the voxels were at the breakup, glowing hot, and streams on to the
// landing point, spreading a little. From there it joins the swirl: each particle takes the
// whirlpool's own flow from where it touched down, cooling to the swirl's blue. On an arm it
// shears away along the arm and fades into it; in the throat it falls fast, whips round and goes
// down into the dark.

#include "common.glsl"
#include "rock.glsl"

layout(location = 0) out vec3 vColor;
layout(location = 1) out float vSoft;

const int   ROCK_PARTICLES = 4096;  // kRockParticles in src/render/renderer.cpp
const int   TRAIL          = 640;   // the first slots are sparks; the rest debris
const float TRAIL_SECONDS  = 0.9;
const float FINAL_CELL     = 0.32;  // the voxel size at the breakup, in radii (sim::SampleFlight)
const vec3  SWIRL_BLUE     = vec3(0.10, 0.36, 1.00);

void cull() {
    gl_Position  = vec4(2.0, 2.0, 2.0, 1.0);
    gl_PointSize = 1.0;
    vColor       = vec3(0.0);
    vSoft        = 0.0;
}

float rand(int k, int i, float salt) { return hash13(vec3(float(i) * 0.731 + salt, rockData(k, 3).z, float(k) + salt * 3.1)); }

vec3 randomInBall(int k, int i, float salt) {
    float z = rand(k, i, salt) * 2.0 - 1.0;
    float a = rand(k, i, salt + 1.0) * TWO_PI;
    float r = pow(rand(k, i, salt + 2.0), 1.0 / 3.0);
    return vec3(sqrt(max(1.0 - z * z, 0.0)) * vec2(cos(a), sin(a)), z) * r;
}

// Draw a point of the given luminosity and colour at a world position, sized and dimmed like the
// whirlpool's particles.
void emit(vec3 pos, float luminosity, vec3 colour, float size) {
    vec4 clip = frame.viewProj * vec4(pos, 1.0);
    if (clip.w <= 0.05 || luminosity <= 1e-4) {
        cull();
        return;
    }
    // Near the vortex the surface can hide the particle from the camera, as with the swirl's own.
    float r = length(pos.xy);
    if (r < rHub() * 3.0) {
        float cross = firstCrossing(pos + vec3(0.0, 0.0, 0.002), frame.camPos.xyz, 14);
        if (cross < 1.0) {
            vec3 x = mix(pos, frame.camPos.xyz, cross);
            luminosity *= 1.0 - surfaceOpacity(length(x.xy), atan(x.y, x.x));
        }
    }
    float dist   = max(length(pos - frame.camPos.xyz), 1e-3);
    float scale  = frame.viewport.y / 1080.0;
    float px     = min(max(1.7 * scale * size, 1.0), frame.render.w);
    float energy = luminosity / (dist * dist) * 60.0 / max(px * px, 1.0);
    gl_PointSize = px;
    gl_Position  = clip;
    vColor       = min(colour * energy, vec3(1e3));
    vSoft        = 0.0;
}

void main() {
    int k = gl_VertexIndex / ROCK_PARTICLES;
    int i = gl_VertexIndex % ROCK_PARTICLES;
    if (k >= rockCount()) {
        cull();
        return;
    }
    vec4  posR   = rockData(k, 0);
    vec4  velH   = rockData(k, 2);
    vec4  state  = rockData(k, 3);
    float radius = posR.w;
    float seed   = state.z;

    if (i == 0) {
        // The glow round it while it burns: a soft halo a few times its size.
        float heat = velH.w;
        vec4  clip = frame.viewProj * vec4(posR.xyz, 1.0);
        if (heat < 0.02 || state.y < 0.05 || clip.w <= 0.05) {
            cull();
            return;
        }
        float dist   = length(posR.xyz - frame.camPos.xyz);
        float pixels = radius / dist * frame.viewport.y / (2.0 * tan(0.4));
        gl_Position  = clip;
        gl_PointSize = min(max(pixels * 6.0, 4.0), frame.render.w);
        vColor       = blackbody(0.75) * heat * heat * state.y * 0.5;
        vSoft        = 2.0;
        return;
    }
    if (i < TRAIL) {
        // Sparks, shed while it burns, drifting back along its path and fading. They leave from
        // its trailing side, so they stream off behind it rather than sit on it.
        float heat = velH.w;
        if (heat < 0.02 || state.y < 0.05) {
            cull();
            return;
        }
        float lag  = rand(k, i, 0.0) * TRAIL_SECONDS;
        float fade = 1.0 - lag / TRAIL_SECONDS;
        vec3  back = -normalize(velH.xyz + vec3(1e-6));
        vec3  pos  = posR.xyz + back * radius * 1.1 - velH.xyz * lag + randomInBall(k, i, 4.0) * radius * (0.5 + 2.5 * lag);
        float temp = heat * (0.55 + 0.45 * fade);
        emit(pos, heat * heat * fade * fade * radius * 90.0 * state.y, blackbody(temp), 1.0);
        return;
    }

    // Debris: only as much as the rock's size calls for, at the size it was when it broke up.
    radius     = rockData(k, 7).w;
    int   j    = i - TRAIL;
    float used = float(ROCK_PARTICLES - TRAIL) * clamp(radius / 0.6, 0.2, 1.0);
    vec4  brk  = rockData(k, 4);
    if (float(j) >= used || brk.w < 0.0) {
        cull();
        return;
    }

    // Its voxel: a random point inside the rock, snapped to the breakup grid, with a little jitter.
    vec3 stretch = rockStretch(seed);
    vec3 q       = randomInBall(k, i, 10.0) * 1.3;
    if (rockSdf(q, seed, stretch) > 0.0) q *= 0.6;
    if (rockSdf(q, seed, stretch) > 0.0) q *= 0.5;
    q = (floor(q / FINAL_CELL) + 0.5) * FINAL_CELL +
        (vec3(rand(k, i, 20.0), rand(k, i, 21.0), rand(k, i, 22.0)) - 0.5) * 0.9 * FINAL_CELL;

    vec4  land   = rockData(k, 5);
    vec4  rotB   = rockData(k, 6);
    vec3  velB   = rockData(k, 7).xyz;
    float since  = brk.w;
    float toLand = max(land.w, 1e-3);
    bool  throat = state.w > 0.5;
    vec3  start  = brk.xyz + rotateByQuat(rotB, q) * radius;

    // Where this particle touches down: spread about the landing point.
    vec2  spread = (randomInBall(k, i, 30.0).xy) * (0.25 + 2.0 * radius) * (throat ? 0.5 : 1.0);
    vec2  xy     = land.xy + spread;
    float r0     = max(length(xy), rEnd() * 1.05);
    float theta0 = atan(xy.y, xy.x);
    vec3  ground = vec3(xy, surfaceHeight(r0) + 0.02);

    float lumBase = 22.0 * sqrt(radius) * (0.6 + 0.8 * rand(k, i, 40.0));
    if (since < toLand) {
        // Streaming on, still hot, along an arc that keeps the rock's momentum.
        float s    = since / toLand;
        vec3  bend = brk.xyz + velB * toLand * 0.5 + (start - brk.xyz) * 1.5;
        vec3  pos  = mix(mix(start, bend, s), mix(bend, ground, s), s);
        emit(pos, lumBase, blackbody(0.85 - 0.25 * s), 1.0);
        return;
    }

    // Joined the swirl: r^1.5 falls linearly (faster in the throat), the angle turns as omega.
    float a      = since - toLand;
    float pull   = throat ? 2.0 : 1.2;
    float u0     = r0 * sqrt(r0);
    float uEnd   = rEnd() * sqrt(rEnd());
    float u      = max(u0 - frame.flow.y * pull * a, uEnd);
    float r      = pow(u, 2.0 / 3.0);
    float theta  = theta0 + frame.flow.x / (frame.flow.y * pull) * log(u0 / u);
    float z      = surfaceHeight(r) + 0.02;
    vec3  pos    = vec3(r * cos(theta), r * sin(theta), z);
    float cool   = smoothstep(0.0, 1.4, a);
    vec3  colour = mix(blackbody(0.6), SWIRL_BLUE, cool);
    float lum    = lumBase * mix(1.0, 0.25, cool);
    if (throat) {
        lum *= exp(min(z, 0.0) / 1.4) * (u > uEnd ? 1.0 : 0.0);
    } else {
        lum *= exp(-a / 1.6);
    }
    emit(pos, lum, colour, 1.0);
}
