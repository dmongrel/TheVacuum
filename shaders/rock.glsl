// Shared by the asteroid shaders: where each asteroid is, its shape, and how it is lit and heated.
// Include after common.glsl. The record layout must match PackRock in src/render/renderer.cpp.
//
// Per asteroid, ROCK_VEC4S vec4s:
//   0: position xyz, radius
//   1: rotation now, quaternion (local to world)
//   2: velocity xyz (units/s), heat 0..1
//   3: voxel size in radii (0 = smooth), solid 1..0, seed, 1 if bound for the throat
//   4: centre at the breakup xyz, seconds since the breakup (negative before it)
//   5: landing point xyz, seconds from the breakup to the landing
//   6: rotation at the breakup
//   7: velocity at the breakup xyz, radius at the breakup

vec4 rockData(int k, int i) { return frame.rocks[k * ROCK_VEC4S + i]; }
int  rockCount() { return int(frame.rockInfo.x + 0.5); }

vec3 rotateByQuat(vec4 q, vec3 v) {
    vec3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}
vec4 conjugateQuat(vec4 q) { return vec4(-q.xyz, q.w); }

// The rock's surface as a signed distance, in units of its radius, local frame. A squashed and
// stretched ball, lumpy at two scales. Not an exact distance: march it with short steps.
vec3 rockStretch(float seed) {
    return vec3(1.0) + 0.24 * (vec3(hash13(vec3(seed, 1.0, 7.0)), hash13(vec3(seed, 2.0, 5.0)),
                                    hash13(vec3(seed, 3.0, 3.0))) * 2.0 - 1.0);
}

float rockSdf(vec3 p, float seed, vec3 stretch) {
    float d = (length(p / stretch) - 1.0) * min(stretch.x, min(stretch.y, stretch.z));
    // Chipped: a few flat faces cut into the ball, with slightly rounded edges.
    for (int i = 0; i < 7; ++i) {
        vec3  h = vec3(hash13(vec3(seed, float(i), 11.0)), hash13(vec3(seed, float(i), 23.0)),
                       hash13(vec3(seed, float(i), 37.0)));
        float z = h.x * 2.0 - 1.0, a = h.y * TWO_PI;
        vec3  n = vec3(sqrt(1.0 - z * z) * vec2(cos(a), sin(a)), z);
        float cut = dot(p, n) - (0.66 + 0.22 * h.z);
        float k = 0.08;
        float m = clamp(0.5 + 0.5 * (cut - d) / k, 0.0, 1.0);
        d = mix(d, cut, m) + k * m * (1.0 - m);
    }
    float lumps = fbm(p * 1.6 + seed * 13.7, 4) - 0.47;
    float grit  = fbm(p * 4.6 + seed * 5.1, 2) - 0.45;
    return d + 0.28 * lumps + 0.07 * grit;
}

// Where the light comes from: the vortex, bright blue-white. The shadow side is lit by the swirl
// glowing below, a deep indigo, and the edges catch a blue rim.
const vec3 VORTEX_LIGHT_AT = vec3(0.0, 0.0, -0.6);
const vec3 KEY_COLOUR      = vec3(0.72, 0.84, 1.00);
const vec3 FILL_COLOUR     = vec3(0.12, 0.09, 0.30);
const vec3 RIM_COLOUR      = vec3(0.25, 0.45, 1.00);

// Glowing hot rock, by temperature 0..1: dull red, orange, then yellow-white.
vec3 blackbody(float t) {
    vec3 c = mix(vec3(0.55, 0.06, 0.01), vec3(1.00, 0.42, 0.07), smoothstep(0.0, 0.5, t));
    return mix(c, vec3(1.00, 0.86, 0.55), smoothstep(0.5, 1.0, t));
}
