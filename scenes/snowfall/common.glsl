const float TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const float HORIZON = -0.50, FOCAL_LENGTH = 1.6, EYE_HEIGHT = 1.7;
const float BREATHS = 40.0, BREATH_METERS = 1.4;
const float CLEARING = 0.45;
const vec2 WINDOW = vec2(0.485, -0.492);

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }
float aspect() { return iResolution.x / iResolution.y; }

vec4 random(uvec2 seed) {
    uvec4 v = uvec4(seed, seed.x * 3u + 11u, seed.y * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzxy * v.wxyz;
        v ^= v >> 16u;
    }
    return vec4(v) / 4294967296.0;
}

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float smooth_noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + ivec2(1, 0)), f.x), mix(hash(cell + ivec2(0, 1)), hash(cell + ivec2(1, 1)), f.x), f.y);
}

float drift_of_air(float seconds) {
    float progress = seconds / LOOP_SECONDS * BREATHS;
    float phase = fract(progress), strength = 0.35 + 0.9 * hash(ivec2(int(floor(progress) + BREATHS) % int(BREATHS), 77));
    return param_breeze * BREATH_METERS * strength * (smoothstep(0.0, 0.10, phase) - smoothstep(0.0, 1.0, phase));
}

vec2 to_screen(vec3 place) { return vec2(place.x, place.y - EYE_HEIGHT) * FOCAL_LENGTH / place.z + vec2(0.0, HORIZON); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
