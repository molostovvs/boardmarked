const float FIELD_TOP_HEIGHT = 0.55;
const float TOP_OF_THE_SMOOTH_FIELD = -0.20;

float crest(float x) { return HORIZON - 0.016 + 0.020 * smooth_noise(vec2(x * 0.7 + 9.0, 3.0)) + 0.006 * smooth_noise(vec2(x * 3.1, 8.0)); }

vec3 sky(vec2 p) {
    float up = max(p.y - HORIZON, 0.0), t = loop_angle();
    float clouds = smooth_noise(vec2(p.x * 0.55 + 0.7 * sin(2.0 * t), up * 2.6 + 0.3 * cos(3.0 * t)) + 60.0) * 0.65
        + smooth_noise(vec2(p.x * 1.4 - 0.6 * sin(3.0 * t), up * 6.0) + 30.0) * 0.35;
    float glow = moonlight(p.x) * exp(-1.9 * up);
    vec3 night = mix(vec3(0.017, 0.026, 0.038), vec3(0.142, 0.184, 0.196), glow) * (0.80 + 0.40 * clouds);
    vec3 day = mix(PAPER, vec3(0.865, 0.885, 0.875), (0.15 + 0.7 * (1.0 - exp(-1.5 * up))) * (0.35 + 0.65 * clouds));
    return mix(night, day, iLight);
}

vec3 field(vec2 p) {
    float distance = min(FOCAL_LENGTH * (EYE_HEIGHT - FIELD_TOP_HEIGHT) / max(HORIZON - p.y, 0.004), 150.0);
    vec2 ground = vec2(p.x * distance / FOCAL_LENGTH, distance);
    float pale = paleness(wind_at(ground, iTime)), patches = smooth_noise(ground * 0.35 + 20.0);
    float lit = 0.20 + 1.18 * pale + 0.18 * patches;
    float tone = mix(0.055 + 0.42 * lit * moonlight(p.x), 0.10 + 0.45 * lit, iLight);
    return mix(grass_color(tone, 0.2 + 0.6 * patches, vec3(1.0)), mist(), haze(distance));
}

vec4 on_screen(vec2 p) { return vec4(p.x / aspect(), p.y, 0.0, 1.0); }
