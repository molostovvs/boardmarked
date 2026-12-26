const float LOOP_SECONDS = 1200.0, UNITS_PER_HEIGHT = 8192.0;
const int CORNER_UNITS = 8;
const ivec2 PERIOD = ivec2(49152, 65536);
const float WIDEST_ASPECT = 5.4;
const float GLOW_PLACE = 0.45;
const int STAR_ROW = 0, COUNT_ROW = 1, FIRST_CORNER_ROW = 2;

float aspect() { return iResolution.x / iResolution.y; }

float pixel_unit() { return iResolution.y * clamp(sqrt(aspect() / 1.6), 0.55, 1.0) / 1440.0; }

float heights_per_field_unit() {
    return max(param_size * clamp(sqrt(aspect() / 1.6), 0.55, 1.0), aspect() / WIDEST_ASPECT);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float near_the_glow(float x) {
    float d = x - GLOW_PLACE;
    return 1.0 / (1.0 + 2.2 * d * d);
}

vec3 sky(vec2 p) {
    float up = max(p.y, 0.0), near = near_the_glow(p.x);
    vec3 night = mix(vec3(0.018, 0.028, 0.062), vec3(0.090, 0.115, 0.215), exp(-up / 0.17));
    night += param_glow * near * vec3(0.32, 0.26, 0.42) * exp(-up / 0.13);
    night = mix(night, param_glow * 0.80, 0.62 * near * exp(-up / 0.040));
    vec3 morning = mix(vec3(0.862, 0.902, 0.922), vec3(0.965, 0.948, 0.918), exp(-up / 0.24));
    morning = mix(morning, param_glow, near * (0.65 * exp(-up / 0.06) + 0.25 * exp(-up / 0.20)));
    return mix(night, morning, iLight);
}
