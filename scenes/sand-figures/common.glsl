const float PI = 3.14159265;
const float SECONDS_OF_A_FIGURE = 20.0;
const float SECONDS_OF_A_BREATH = 3.0;
const float PLATE_BEYOND_SCREEN = 1.03;

float aspect() { return iResolution.x / iResolution.y; }

vec2 half_plate() { return vec2(aspect(), 1.0) * PLATE_BEYOND_SCREEN; }

vec4 random(uvec2 seed) {
    uvec4 v = uvec4(seed, seed.x ^ 2654435769u, seed.y + 71u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzxy * v.wxyz;
        v ^= v >> 16u;
    }
    return vec4(v) / 4294967296.0;
}

float lamp_light(vec2 place) {
    vec2 from_lamp = place - vec2(-0.45 * aspect(), 0.55);
    return exp(-0.30 * dot(from_lamp, from_lamp));
}

float loudness() {
    float since_change = mod(iTime, SECONDS_OF_A_FIGURE), left = SECONDS_OF_A_FIGURE - since_change;
    float swell = smoothstep(0.0, 2.4, since_change), settled = smoothstep(8.0, 11.0, since_change);
    float murmur = 0.30 + 0.09 * sin(2.0 * PI * since_change / SECONDS_OF_A_BREATH);
    return swell * mix(1.0, murmur, settled) * smoothstep(0.0, 0.8, left);
}
