#version 450
#extension GL_GOOGLE_include_directive : require

// Places every particle at its point in life and decides how bright it looks.
//
// All particles live the same life, each offset by its own phase. Born at the outer end of an arm,
// a particle spirals in, faster as it goes (src/sim/whirlpool.h has the formulas), brightens toward
// the hub, then drops down the throat and fades into the dark, where its life ends and it is born
// again at the edge.

#include "common.glsl"

layout(set = 0, binding = 1, std430) readonly buffer Particles {
    vec4 particles[];  // three vec4s per particle; see sim::Particle
};

layout(location = 0) out vec3 vColor;
layout(location = 1) out float vSoft;

const uint KIND_ARM = 0u, KIND_DIFFUSE = 1u, KIND_HIGHLIGHT = 2u, KIND_GLOW = 3u;

void cull() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // outside the clip volume
    gl_PointSize = 1.0;
    vColor = vec3(0.0);
    vSoft = 0.0;
}

void main() {
    uint i = uint(gl_VertexIndex) * 3u;
    vec4 a = particles[i], b = particles[i + 1u], c = particles[i + 2u];
    uint kind = uint(a.w + 0.5);
    int  arm  = int(a.x + 0.5);

    float life = frame.timing.y;
    float s    = fract(cycleTime() / life + c.x);  // 0 at birth, 1 at the bottom of the throat
    float age  = s * life;

    // r^1.5 falls linearly; the angle turned is the integral of omega over the fall.
    float u0 = frame.flow.z;
    float u  = max(u0 - frame.flow.y * age, 1e-4);
    float r  = pow(u, 2.0 / 3.0) * (1.0 + a.z);
    float turned = frame.flow.x / frame.flow.y * log(u0 / u);
    // A particle's offset from its arm scales with the arm's width there; the diffuse sheet's
    // offset is its place round the whole whirlpool, so it is left alone.
    float offset = kind == KIND_DIFFUSE ? a.y : a.y * armWidening(r);
    float theta  = frame.arms[arm].x + patternAngle() - frame.timing.x * age + turned + offset;

    // Ride just above the surface: a thin sheet on the swirl, hugging the walls in the throat.
    float lip   = rHub();
    float thick = 0.035 + 0.05 * smoothstep(lip, rOut(), r);
    float z     = surfaceHeight(r) + c.z * thick;
    vec3  pos   = vec3(r * cos(theta), r * sin(theta), z);

    // Brightness over a life: fades in at the edge, brightens toward the hub, then dims down the
    // throat into black.
    float luminosity = b.w;
    luminosity *= smoothstep(0.0, 0.06, s);
    luminosity *= min(pow(rOut() / r, 1.15), 14.0) * (1.0 - 0.45 * calm(r));
    luminosity *= exp(min(surfaceHeight(r), 0.0) / 1.4);
    if (kind == KIND_DIFFUSE) luminosity *= 1.1;
    if (kind == KIND_ARM) luminosity *= 0.4;
    if (kind == KIND_HIGHLIGHT) luminosity *= 0.5 * (1.0 - 0.5 * calm(r));
    if (kind == KIND_GLOW) luminosity *= 1.0 - 0.8 * calm(r);
    if (kind == KIND_ARM || kind == KIND_HIGHLIGHT) {
        luminosity *= armPatches(r, theta);
        // The arms stay dim, close to the blue between them, until they pour into the throat.
        luminosity *= mix(0.4, 1.0, 1.0 - smoothstep(rHub() * 0.95, rHub() * 1.7, r));
    }
    if (r > rHub() * 1.4) luminosity *= 1.0 - dustExtinction(r, theta);
    if (luminosity <= 1e-4) {
        cull();
        return;
    }

    vec4 clip = frame.viewProj * vec4(pos, 1.0);
    if (clip.w <= 0.05) {
        cull();
        return;
    }

    // Near the vortex the surface can stand between a particle and the camera: the throat's walls
    // hide each other, and the opaque ring round the mouth hides the throat from low angles.
    vec3 cam = frame.camPos.xyz;
    if (r < lip * 3.0) {
        float cross = firstCrossing(pos + vec3(0.0, 0.0, 0.002), cam, 14);
        if (cross < 1.0) {
            vec3 x = mix(pos, cam, cross);
            luminosity *= 1.0 - surfaceOpacity(length(x.xy), atan(x.y, x.x));
            if (luminosity <= 1e-4) {
                cull();
                return;
            }
        }
    }

    float dist = max(length(pos - cam), 1e-3);
    float flux = luminosity / (dist * dist);

    // Unresolved points, about two pixels at 1080p and scaled with the window. A glowing ball has a
    // size in the world, so it grows as the camera comes close.
    float scale = frame.viewport.y / 1080.0;
    float px = kind == KIND_GLOW ? max(2.0 * c.y * frame.render.y / dist, 3.0) : max(1.7 * scale * c.y, 1.0);
    px = min(px, frame.render.w);
    gl_PointSize = px;
    gl_Position = clip;

    // The sprite's energy is fixed whatever its size, so a big sprite is a dim one.
    float energy = flux * 60.0 / max(px * px, 1.0);
    // Out where the swirl is calm, a violet or lilac particle fades back toward the swirl's blue.
    vec3 colour = b.rgb;
    if (kind == KIND_ARM || kind == KIND_GLOW) colour = mix(colour, vec3(0.10, 0.34, 1.0), 0.75 * calm(r));
    vColor = min(colour * energy, vec3(1e3));
    vSoft = kind == KIND_GLOW ? 2.0 : 0.0;
}
