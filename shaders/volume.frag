#version 450
#extension GL_GOOGLE_include_directive : require

// The whirlpool's surface: the glowing gas of the swirl and the walls of the throat. The output is
// (light, transmittance): the blend multiplies whatever is behind (the sky) by the transmittance
// and adds the light.
//
// The camera is always above the surface, so each view ray is followed to the first point where it
// dips below it. Out on the swirl that point shows the gas, and the surface hides some of what lies
// beyond; round the vortex it hides all of it. Down the mouth, the ray meets the throat's walls,
// which fade into black with depth, and the bottom of the throat is black.

#include "common.glsl"

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

const vec3 SWIRL_COLOUR = vec3(0.08, 0.34, 1.00);  // electric blue, on the arms
const vec3 DEEP_COLOUR  = vec3(0.07, 0.16, 0.95);  // the deeper blue between the arms
const vec3 VIOLET       = vec3(0.42, 0.22, 1.00);  // the purplish strands along the arms
const vec3 HOT_COLOUR   = vec3(0.30, 0.62, 1.00);  // where the swirl crowds into the lip
const float FLOOR       = -14.0;                   // below the bottom of the throat

vec3 viewRay(vec2 uv) {
    vec4 world = frame.invViewProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    return normalize(world.xyz / world.w - frame.camPos.xyz);
}

// The swirl's light at a point on the surface.
vec3 swirlLight(float r, float theta) {
    float arms   = armDensity(r, theta);
    float clumps = settle(flowNoise(r, theta, 0.0, 1.3, 3), 0.5, r);
    float fine   = settle(flowNoise(r, theta, 3.0, 4.5, 2), 0.5, r);

    // Brighter inward, steeply, as the flow crowds together; dimmer still where the swirl is calm;
    // fading in from the outer edge.
    float radial = min(pow(rOut() / r, 1.1), 12.0) * (1.0 - 0.45 * calm(r))
                 * (1.0 - smoothstep(rOut() * 0.70, rOut() * 1.02, r));
    float body   = arms * (0.15 + 0.7 * clumps * clumps) * (0.5 + 1.0 * fine * fine) * armPatches(r, theta)
                 * mix(0.4, 1.0, 1.0 - smoothstep(rHub() * 0.95, rHub() * 1.7, r));
    float sheet  = 0.45 * (0.3 + clumps) * (0.6 + 0.8 * fine);
    vec3  light  = (SWIRL_COLOUR * body + DEEP_COLOUR * sheet) * radial;

    // Now and then a thin purplish strand, drawn out along an arm by the shear of the flow.
    float strandMask = smoothstep(0.39, 0.60, flowNoise(r, theta, 31.0, 0.7, 2)) * smoothstep(0.15, 0.6, arms);
    float ridge      = 1.0 - abs(2.0 * flowNoise(r, theta, 37.0, 2.6, 2) - 1.0);
    float strand     = ridge * ridge * ridge * ridge;
    float violet     = 1.0 - calm(r);
    light += VIOLET * strand * strandMask * 1.5 * violet * violet * radial;

    light *= 1.0 - dustExtinction(r, theta);

    // A bright ring of gas packed against the lip.
    // (Squared by hand: pow() of a negative base is undefined, and NaN on some drivers.)
    float dl  = (r - rHub() * 1.15) / (rHub() * 0.35);
    float lip = exp(-dl * dl);
    float grain = flowNoise(r, theta, 7.0, 9.0, 2);
    light += HOT_COLOUR * lip * fine * fine * (0.3 + 1.6 * grain * grain) * 2.4;
    return light * 0.045;
}

// The throat's walls at depth z (negative): streaks spiralling down, darkening into nothing.
vec3 throatLight(float r, float theta, float z) {
    float streaks = flowNoise(r, theta, z * 0.6, 3.0, 3);
    float fade    = exp(z / 1.1);
    return mix(SWIRL_COLOUR, HOT_COLOUR, fade) * (0.2 + 1.6 * streaks * streaks) * fade * 0.30;
}

void main() {
    vec3 ro = frame.camPos.xyz;
    vec3 rd = viewRay(vUV);

    // Looking up or level: only the sky.
    if (rd.z > -1e-4) {
        outColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // Search from where the ray reaches the plane z = 0 down to the floor. The surface lies at or
    // below z = 0, so the crossing is never before that.
    float t0 = max(-ro.z / rd.z, 0.0);
    float t1 = (FLOOR - ro.z) / rd.z;
    vec3  p0 = ro + rd * t0;
    vec3  p1 = ro + rd * t1;
    float f  = firstCrossing(p0, p1, 56);
    if (f > 1.0) {
        outColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3  hit   = mix(p0, p1, f);
    float r     = length(hit.xy);
    float theta = atan(hit.y, hit.x);

    vec3  light;
    float trans;
    if (r < rHub() && hit.z < surfaceHeight(rHub()) + 0.05) {
        light = throatLight(r, theta, hit.z);
        trans = 0.0;
    } else {
        light = swirlLight(r, theta);
        // Seen at a slant, the thin glowing layer is longer along the ray.
        light *= min(1.0 / max(-rd.z, 1e-3), 3.0);
        trans = 1.0 - surfaceOpacity(r, theta);
    }

    // One NaN here would spread through the bloom over the whole screen: drop it.
    if (any(isnan(light)) || any(isinf(light)) || isnan(trans)) {
        light = vec3(0.0);
        trans = 1.0;
    }
    outColor = vec4(min(light, vec3(1e4)), clamp(trans, 0.0, 1.0));
}
