#version 450
#extension GL_GOOGLE_include_directive : require

// Traces one asteroid inside its quad. While it is whole the surface is followed smoothly; as it
// breaks up it is drawn as voxels instead, sampled on a grid that grows coarser, so the rock turns
// blocky before it comes apart.
//
// Lit from the vortex, bright blue-white; the side away from it takes the indigo of the swirl
// glowing below, with a blue rim. As it falls it heats up, glowing on the side it travels toward.
// Output: colour, and how much of the rock is left (the blend lays it over the scene).

#include "common.glsl"
#include "rock.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) flat in int vRock;
layout(location = 0) out vec4 outColor;

const float BOUND = 1.6;  // the bounding sphere, in radii

vec3 smoothNormal(vec3 p, float seed, vec3 stretch) {
    const vec2 e = vec2(0.012, -0.012);
    return normalize(e.xyy * rockSdf(p + e.xyy, seed, stretch) + e.yyx * rockSdf(p + e.yyx, seed, stretch) +
                     e.yxy * rockSdf(p + e.yxy, seed, stretch) + e.xxx * rockSdf(p + e.xxx, seed, stretch));
}

void main() {
    int   k      = vRock;
    vec4  posR   = rockData(k, 0);
    vec4  rot    = rockData(k, 1);
    vec4  velH   = rockData(k, 2);
    vec4  state  = rockData(k, 3);
    float radius = posR.w;
    float cell   = state.x;
    float seed   = state.z;
    vec3  stretch = rockStretch(seed);

    // The view ray, in the rock's own frame and in units of its radius.
    vec3 ro = frame.camPos.xyz;
    vec3 rd = normalize(vWorld - ro);
    vec3 oc = (ro - posR.xyz) / radius;
    float b = dot(oc, rd);
    float c = dot(oc, oc) - BOUND * BOUND;
    float h = b * b - c;
    if (h < 0.0) discard;
    h = sqrt(h);
    float tEnter = max(-b - h, 0.0), tExit = -b + h;
    vec4  inv = conjugateQuat(rot);
    vec3  lo  = rotateByQuat(inv, oc + rd * tEnter);
    vec3  ld  = rotateByQuat(inv, rd);
    float len = tExit - tEnter;

    bool hit = false;
    vec3 p = lo, nLocal = vec3(0.0, 0.0, 1.0);
    if (cell <= 0.0) {
        // Whole: march the surface.
        float t = 0.0;
        for (int i = 0; i < 72 && t < len; ++i) {
            p = lo + ld * t;
            float d = rockSdf(p, seed, stretch);
            if (d < 0.0015) {
                hit = true;
                break;
            }
            t += max(d * 0.6, 0.004);
        }
        if (hit) nLocal = smoothNormal(p, seed, stretch);
    } else {
        // Breaking up: step through the voxel grid; a voxel is solid if its centre is inside the
        // rock. Its face gives the normal, so it shades as a cube.
        vec3  cellF = floor(lo / cell);
        vec3  stp   = sign(ld);
        vec3  safe  = vec3(abs(ld.x) > 1e-6 ? ld.x : 1e-6, abs(ld.y) > 1e-6 ? ld.y : 1e-6, abs(ld.z) > 1e-6 ? ld.z : 1e-6);
        vec3  tMax  = ((cellF + max(stp, 0.0)) * cell - lo) / safe;
        vec3  tDel  = abs(cell / safe);
        vec3  face  = -stp * vec3(1.0, 0.0, 0.0);
        float t     = 0.0;
        for (int i = 0; i < 160 && t < len; ++i) {
            if (rockSdf((cellF + 0.5) * cell, seed, stretch) < 0.0) {
                hit    = true;
                p      = lo + ld * t;
                nLocal = face;
                break;
            }
            if (tMax.x < tMax.y && tMax.x < tMax.z) {
                t = tMax.x; tMax.x += tDel.x; cellF.x += stp.x; face = vec3(-stp.x, 0.0, 0.0);
            } else if (tMax.y < tMax.z) {
                t = tMax.y; tMax.y += tDel.y; cellF.y += stp.y; face = vec3(0.0, -stp.y, 0.0);
            } else {
                t = tMax.z; tMax.z += tDel.z; cellF.z += stp.z; face = vec3(0.0, 0.0, -stp.z);
            }
        }
    }
    if (!hit) discard;

    vec3 world = posR.xyz + rotateByQuat(rot, p) * radius;
    vec3 n     = rotateByQuat(rot, nLocal);
    vec3 v     = -rd;

    // Stone, grey with a little brown, mottled.
    float mottle = fbm(p * 5.0 + seed * 3.3, 3);
    vec3  albedo = vec3(0.36, 0.33, 0.30) * (0.65 + 0.7 * mottle);

    // The vortex lights it; the nearer the vortex, the brighter.
    vec3  toLight = VORTEX_LIGHT_AT - world;
    float dist2   = dot(toLight, toLight);
    vec3  l       = toLight * inversesqrt(dist2);
    float ndl     = dot(n, l);
    vec3  light   = KEY_COLOUR * max(ndl, 0.0) * 9.0 / (1.0 + dist2 / 60.0);
    light += FILL_COLOUR * (0.55 - 0.45 * ndl) * 0.5;
    vec3 colour = albedo * light;
    float rim = 1.0 - max(dot(n, v), 0.0);
    colour += RIM_COLOUR * rim * rim * rim * 0.12;

    // Heat: the face it travels toward glows first and hottest.
    float heat = velH.w;
    if (heat > 0.0) {
        vec3  ahead = normalize(velH.xyz + vec3(1e-6));
        float lead  = max(dot(n, ahead), 0.0);
        float temp  = min(heat * (0.3 + 0.8 * lead * sqrt(lead)) * (0.85 + 0.3 * mottle), 1.1);
        colour = mix(colour, colour * 0.4, heat) + blackbody(temp) * temp * temp * 14.0;
        // The sheath of glowing air round its leading edge.
        colour += blackbody(0.8) * rim * rim * lead * heat * heat * 8.0;
    }

    if (any(isnan(colour))) colour = vec3(0.0);
    outColor = vec4(min(colour, vec3(1e3)), state.y);
}
