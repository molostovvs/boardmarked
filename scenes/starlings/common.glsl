const float TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const float HORIZON = -0.80;

float turns(int in_one_loop) { return TAU * float(in_one_loop) * iTime / LOOP_SECONDS; }

vec4 random(uint seed) {
    uvec4 v = uvec4(seed, seed + 71u, seed * 3u + 11u, seed * 7u + 5u) * 1664525u + 1013904223u;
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

float noise(vec2 p) {
    vec2 f = fract(p);
    ivec2 cell = ivec2(floor(p));
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + ivec2(1, 0)), f.x),
               mix(hash(cell + ivec2(0, 1)), hash(cell + ivec2(1, 1)), f.x), f.y);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
