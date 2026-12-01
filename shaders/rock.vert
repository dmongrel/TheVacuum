#version 450
#extension GL_GOOGLE_include_directive : require

// One quad per asteroid, facing the camera and large enough to cover the rock whichever way it
// has turned. rock.frag traces the rock inside it. Instance k is asteroid k; six vertices each.

#include "common.glsl"
#include "rock.glsl"

layout(location = 0) out vec3 vWorld;
layout(location = 1) flat out int vRock;

void main() {
    int  k    = gl_InstanceIndex;
    vRock     = k;
    vec4 posR = rockData(k, 0);
    if (k >= rockCount() || rockData(k, 3).y <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // outside the clip volume
        vWorld      = vec3(0.0);
        return;
    }

    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 c = corners[gl_VertexIndex];

    // The bounding sphere is 1.6 radii; at the nearest the camera is 2.6 radii plus half a unit off,
    // so a quad 1.3 times the sphere's radius, pulled toward the camera, always covers it.
    vec3  toRock = posR.xyz - frame.camPos.xyz;
    vec3  dir    = normalize(toRock);
    vec3  right  = normalize(cross(dir, abs(dir.z) > 0.99 ? vec3(1, 0, 0) : vec3(0, 0, 1)));
    vec3  up     = cross(right, dir);
    float bound  = 1.6 * posR.w;
    vec3  centre = posR.xyz - dir * bound;
    float reach  = bound * 1.3 * length(toRock) / max(length(toRock) - bound, 1e-3);
    vWorld       = centre + (right * c.x + up * c.y) * reach;
    gl_Position  = frame.viewProj * vec4(vWorld, 1.0);
}
