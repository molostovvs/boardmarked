const float FIELD_TOP_HEIGHT = 0.55;

float crest(float x) { return HORIZON - 0.016 + 0.020 * smooth_noise(vec2(x * 0.7 + 9.0, 3.0)) + 0.006 * smooth_noise(vec2(x * 3.1, 8.0)); }

float tree_line(float x, float seed) {
    float grove = smoothstep(0.20, 0.72, smooth_noise(vec2(x * 1.7, seed)) + 0.25 * smooth_noise(vec2(x * 7.0, seed + 5.0)) - 0.12);
    float crowns = 0.55 + 0.25 * smooth_noise(vec2(x * 9.0, seed + 11.0)) + 0.16 * abs(sin(x * 31.0 + 5.0 * smooth_noise(vec2(x * 6.0, seed)))) + 0.09 * smooth_noise(vec2(x * 110.0, seed + 13.0));
    return 0.10 + grove * crowns;
}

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

vec3 far_woods(vec3 behind, float x, float up) {
    vec3 far_trees = mix(vec3(0.078, 0.100, 0.106), vec3(0.845, 0.850, 0.810), iLight), near_trees = mix(vec3(0.050, 0.066, 0.070), vec3(0.765, 0.780, 0.725), iLight);
    vec3 color = mix(behind, far_trees, 0.8 * smoothstep(-0.004, 0.004, 0.005 + 0.10 * tree_line(x + 4.0, 20.0) - up));
    return mix(color, near_trees, 0.9 * smoothstep(-0.002, 0.002, 0.075 * tree_line(x, 40.0) - 0.006 - up));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    const float TALLEST_WOODS = 0.13;
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float pixel = 2.0 / iResolution.y, above_field = p.y - crest(p.x);
    vec3 color = vec3(0.0);
    if (above_field > -pixel) {
        color = sky(p);
        if (p.y < HORIZON + TALLEST_WOODS) color = far_woods(color, p.x, p.y - HORIZON);
        color = mix(color, mist(), 0.75 * exp(-max(above_field, 0.0) / 0.022));
    }
    if (above_field < pixel) color = mix(color, field(p), smoothstep(pixel, -pixel, above_field));
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
