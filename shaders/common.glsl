// Shared by every shader: the frame's uniforms and the whirlpool model they describe.
//
// Frame: the whirlpool's axis on z, its surface near the xy plane, the camera always above it.
// It turns counter-clockwise seen from above. See src/sim/whirlpool.h for the model; the layout
// of Frame must match FrameUniforms in src/render/renderer.cpp.

#define ARM_COUNT 3
#define MAX_ROCKS 6     // asteroids in view at once (kMaxRocks in src/render/renderer.cpp)
#define ROCK_VEC4S 8    // vec4s per asteroid; see shaders/rock.glsl

layout(set = 0, binding = 0, std140) uniform Frame {
    mat4 viewProj;
    mat4 invViewProj;
    vec4 camPos;    // xyz: camera; w: seconds into the particles' life cycle (time mod lifetime)
    vec4 viewport;  // width, height, 1/width, 1/height (pixels)
    vec4 render;    // x: exposure, y: focal length in pixels, z: frame number, w: max point size
    vec4 flow;      // x: spin C (omega = C / r^1.5), y: inflow (r^1.5 per s), z: rOut^1.5, w: pattern angle
    vec4 shape;     // x: rOut, y: rHub, z: rEnd, w: depth
    vec4 timing;    // x: pattern speed (rad/s), y: lifetime (s), z: flow-noise phase 0..1, w: arm spread
    vec4 arms[ARM_COUNT];  // per arm: (birth angle at t = 0, weight, 0, 0)
    vec4 rockInfo;         // x: asteroids in use (0..MAX_ROCKS)
    vec4 rocks[MAX_ROCKS * ROCK_VEC4S];
} frame;

const float PI     = 3.14159265358979;
const float TWO_PI = 6.28318530717959;

float cycleTime()    { return frame.camPos.w; }
float rOut()         { return frame.shape.x; }
float rHub()         { return frame.shape.y; }
float rEnd()         { return frame.shape.z; }
float patternAngle() { return frame.flow.w; }

float wrapPi(float a) { return a - TWO_PI * floor((a + PI) / TWO_PI); }

float angularSpeed(float r) {
    r = max(r, 0.05);
    return frame.flow.x / (r * sqrt(r));
}

// Height of the whirlpool's surface: flat outside, dished toward the hub, then the throat.
float surfaceHeight(float r) {
    r = max(r, 0.05);
    if (r >= rOut()) return 0.0;
    return -frame.shape.w * (1.0 / (r * r) - 1.0 / (rOut() * rOut()));
}

// The angle of an arm's centre line at radius r: where the particles born on that arm have got to.
// A particle at r is (rOut^1.5 - r^1.5) / inflow seconds old and has turned (C / inflow) ln(u0 / u).
float armTheta(int i, float r) {
    float u0  = frame.flow.z;
    float u   = max(r * sqrt(r), 1e-4);
    float age = (u0 - u) / frame.flow.y;
    float turned = frame.flow.x / frame.flow.y * log(u0 / u);
    return frame.arms[i].x + patternAngle() - frame.timing.x * age + turned;
}

// How calm the swirl is at radius r: 0 near the vortex, where matter is torn apart and the
// energy is, rising to 1 at the outer edge. Toward the edge everything dims, the violet fades back
// into blue, and the blobs, clumps, dust and glows even out, so the outer swirl is quiet and
// nearly uniform.
float calm(float r) { return smoothstep(rHub() * 2.0, rOut() * 0.9, r); }

// Pull a variation toward its mean as the swirl calms: full strength near the vortex, a third of
// it at the edge.
float settle(float x, float mean, float r) { return mix(x, mean, 0.7 * calm(r)); }

// How much wider than armSpread the arms are at radius r: narrow where they pour into the vortex,
// widening outward until, near the edge, they all but fill the gaps between them.
float armWidening(float r) {
    return 0.7 + 1.1 * smoothstep(rHub() * 1.5, rOut(), r);
}

// The arms' angular spread (one standard deviation, radians) at radius r.
float armSpreadAt(float r) { return frame.timing.w * armWidening(r); }

// How strongly the arms cover (r, theta): 1 on an arm's centre line, falling off with the same
// angular spread the particles have.
float armDensity(float r, float theta) {
    float sum = 0.0;
    float spread = armSpreadAt(r);
    for (int i = 0; i < ARM_COUNT; ++i) {
        float d = wrapPi(theta - armTheta(i, r)) / spread;
        sum += frame.arms[i].y * exp(-0.5 * d * d);
    }
    return sum;
}

// ---- noise ---------------------------------------------------------------------------------

float hash13(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

float valueNoise(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(i);
    float n100 = hash13(i + vec3(1, 0, 0));
    float n010 = hash13(i + vec3(0, 1, 0));
    float n110 = hash13(i + vec3(1, 1, 0));
    float n001 = hash13(i + vec3(0, 0, 1));
    float n101 = hash13(i + vec3(1, 0, 1));
    float n011 = hash13(i + vec3(0, 1, 1));
    float n111 = hash13(i + vec3(1, 1, 1));
    return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
               mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

float fbm(vec3 p, int octaves) {
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise(p);
        p = p * 2.03 + vec3(17.1, 3.7, 9.2);
        amp *= 0.5;
    }
    return sum;
}

// Noise that moves with the swirl. Sampling it in co-rotating coordinates makes its clumps stream
// round, shearing into streaks as the inside laps the outside. Left alone the shear would wind
// everything into rings; two layers that each reset every FLOW_PERIOD, half a period apart and
// cross-faded, keep the motion without the winding.
const float FLOW_PERIOD = 6.0;  // seconds

float flowLayer(float r, float theta, float z, float age, float seed, float freq, int octaves) {
    float a = theta - angularSpeed(r) * age;  // back to where this gas was `age` seconds ago
    vec3  q = vec3(r * cos(a), r * sin(a), z);
    return fbm(q * freq + seed, octaves);
}

float flowNoise(float r, float theta, float z, float freq, int octaves) {
    float f = frame.timing.z;
    float a = flowLayer(r, theta, z, f * FLOW_PERIOD, 0.0, freq, octaves);
    float b = flowLayer(r, theta, z, fract(f + 0.5) * FLOW_PERIOD, 41.7, freq, octaves);
    return mix(a, b, abs(2.0 * f - 1.0));
}

// The same, with blobs drawn out along the flow: `stretch` times as long round the whirlpool as
// they are wide across it. The radius feeds a third axis, so the noise varies faster across the
// flow than along it.
float flowLayerLong(float r, float theta, float age, float seed, float freq, float stretch) {
    float a = theta - angularSpeed(r) * age;
    vec3  q = vec3(r * cos(a), r * sin(a), r * sqrt(stretch * stretch - 1.0));
    return fbm(q * freq + seed, 3);
}

float flowNoiseLong(float r, float theta, float seed, float freq, float stretch) {
    float f = frame.timing.z;
    float a = flowLayerLong(r, theta, f * FLOW_PERIOD, seed, freq, stretch);
    float b = flowLayerLong(r, theta, fract(f + 0.5) * FLOW_PERIOD, seed + 41.7, freq, stretch);
    return mix(a, b, abs(2.0 * f - 1.0));
}

// ---- patches that ride the flow ------------------------------------------------------------

// Where the material now at (r, theta) sits in the flow, as two numbers that stay fixed for it as
// it travels: x, the angle it was born at (relative to the arm pattern), and y, its birth time
// (both as a share of a turn or a life). A particle's x and y never change, so noise drawn in
// these coordinates moves exactly with the particles. One cell spans a few seconds of birth time:
// out on the disc that is a short, fat blob drawn out along the flow; near the vortex, where the
// flow turns fast and the shear is strong, the same cell is a long thin streak.
vec2 flowTracer(float r, float theta) {
    float u      = max(r * sqrt(r), 1e-4);
    float age    = (frame.flow.z - u) / frame.flow.y;
    float turned = frame.flow.x / frame.flow.y * log(frame.flow.z / u);
    float born   = theta - patternAngle() + frame.timing.x * age - turned;
    return vec2(fract(born / TWO_PI), fract(age / frame.timing.y - cycleTime() / frame.timing.y));
}

// Value noise that tiles with the given whole-number period on each axis, so it has no seam where
// the tracer's coordinates wrap.
float tiledNoise(vec2 p, vec2 period, float seed) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n00 = hash13(vec3(mod(i, period), seed));
    float n10 = hash13(vec3(mod(i + vec2(1, 0), period), seed));
    float n01 = hash13(vec3(mod(i + vec2(0, 1), period), seed));
    float n11 = hash13(vec3(mod(i + vec2(1, 1), period), seed));
    return mix(mix(n00, n10, f.x), mix(n01, n11, f.x), f.y);
}

float tiledFbm(vec2 q, vec2 cells, float seed) {
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < 3; ++i) {
        sum += amp * tiledNoise(q * cells, cells, seed + float(i) * 7.3);
        cells *= 2.0;
        amp *= 0.5;
    }
    return sum / 0.875;
}

const vec2 PATCH_CELLS = vec2(48.0, 16.0);  // across: 48 per turn; along: 16 per life

// ---- dust ----------------------------------------------------------------------------------

// How much light dark dust swallows at (r, theta), 0 to 0.95. Lanes run along the inner edge
// of each arm, broken into blobs that ride the flow, with stray dark wisps between the arms. The
// dust thins out toward the lip, so the mouth of the vortex stays the brightest part, and toward
// the outer edge. The gas and the particles both pass through it.
float dustExtinction(float r, float theta) {
    float reach = smoothstep(rHub() * 1.4, rHub() * 3.2, r) * (1.0 - smoothstep(rOut() * 0.75, rOut(), r));
    if (reach <= 0.0) return 0.0;
    float lane = 0.0;
    float spread = armSpreadAt(r);
    for (int i = 0; i < ARM_COUNT; ++i) {
        float d = (wrapPi(theta - armTheta(i, r)) - 1.1 * spread) / (1.2 * spread);
        lane += exp(-0.5 * d * d);
    }
    float patches = flowNoiseLong(r, theta, 11.0, 0.55, 2.5);
    float strays  = flowNoiseLong(r, theta, 23.0, 0.9, 2.5);
    float dust = min(lane, 1.0) * smoothstep(0.40, 0.56, patches)
               + 0.75 * smoothstep(0.60, 0.72, strays);
    return clamp(dust, 0.0, 1.0) * 0.95 * reach * (1.0 - 0.55 * calm(r));
}

// How bright the arms are at (r, theta), as a factor round 1. Out on the disc the arms break into
// bright blobs, the same shape as the dust; toward the vortex the variation turns into streaks
// that ride the flow, wound thin by its shear.
float armPatches(float r, float theta) {
    float n     = tiledFbm(flowTracer(r, theta), PATCH_CELLS, 53.0);
    float blobs = mix(0.15, 1.7, smoothstep(0.40, 0.62, flowNoiseLong(r, theta, 53.0, 0.55, 2.5)));
    float lines = mix(0.75, 1.2, n);
    return settle(mix(lines, blobs, smoothstep(rHub() * 1.6, rHub() * 3.6, r)), 1.0, r);
}

// ---- the surface ---------------------------------------------------------------------------

// How much of what lies below the surface it hides at (r, theta). Opaque round the vortex, so the
// throat can only be seen from above, down its mouth; thinner out among the arms, so the far sky
// still shows through between them; nothing past the outer edge.
float surfaceOpacity(float r, float theta) {
    float arms  = min(armDensity(r, theta), 1.0);
    float outer = 0.30 + 0.60 * arms;
    float inner = 1.0 - smoothstep(rHub() * 1.6, rHub() * 3.6, r);
    float edge  = 1.0 - smoothstep(rOut() * 0.80, rOut() * 1.04, r);
    return max(outer, inner) * edge;
}

// The first point where the segment from p (above the surface) toward q crosses below it, as a
// fraction of the way; 2.0 if it never does. Samples crowd near p, where a crossing usually is.
float firstCrossing(vec3 p, vec3 q, int steps) {
    float prev = 0.0;
    for (int i = 1; i <= steps; ++i) {
        float s = float(i) / float(steps);
        s = s * s;
        vec3 x = mix(p, q, s);
        if (x.z < surfaceHeight(length(x.xy))) {
            // Refine between the last point above and this one.
            float lo = prev, hi = s;
            for (int k = 0; k < 6; ++k) {
                float m = 0.5 * (lo + hi);
                vec3  y = mix(p, q, m);
                if (y.z < surfaceHeight(length(y.xy))) hi = m; else lo = m;
            }
            return hi;
        }
        prev = s;
    }
    return 2.0;
}
