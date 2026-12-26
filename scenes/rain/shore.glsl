const vec3 PAPER = vec3(0.945, 0.940, 0.925);
const float FAR_HILLS = 0.150, NEAR_HILLS = 0.060, HIGHEST_HILL = 0.24, HIGHEST_TREE = 0.050, SHARP = 0.01;
const int TREES = 71;

vec3 wash(vec3 night, float ink) { return mix(param_color * night, mix(PAPER, param_color, min(ink * mix(1.0, param_brightness, 0.35), 1.0)), iLight); }

vec3 sky(vec2 p) {
    float t = loop_angle(), up = max(p.y, 0.0), height = 1.5 - 1.5 * exp(-0.8 * up);
    float clouds = 0.6 * smooth_noise(vec2(p.x * 0.9 + 0.5 * sin(3.0 * t), height * 2.4 + 0.4 * cos(5.0 * t)) + 20.0)
        + 0.4 * smooth_noise(vec2(p.x * 2.1 - 0.6 * sin(4.0 * t), height * 5.0) + 50.0);
    float glow = mix(0.36, 1.0, exp(-1.3 * up)) * (0.72 + 0.56 * clouds);
    return wash(vec3(0.200, 0.243, 0.285) * glow, 0.02 + 0.16 * height * (0.5 + clouds) + 0.10 * clouds);
}

float ridge(float x, int row) {
    return 0.35 + 0.8 * smooth_noise(x * 0.9 + 3.0 * float(row), row) + 0.22 * smooth_noise(x * 3.1, row + 1)
        + 0.06 * smooth_noise(x * 17.0, row + 2) + 0.05 * smooth_noise(x * 47.0, row + 3);
}

float grove(float x, int row) { return smoothstep(0.25, 0.75, smooth_noise(x * 2.3, row)); }

float inside_spruces(float x, float above_ground, float spacing, float tallest, int row) {
    float inside = -1.0;
    int middle = int(floor(x / spacing));
    for (int i = middle - 1; i <= middle + 1; i++) {
        float trunk = (float(i) + 0.15 + 0.7 * hash(ivec2(i, row))) * spacing;
        float below_tip = tallest * grove(trunk, row + 2) * (0.25 + 0.75 * hash(ivec2(i, row + 1))) - above_ground;
        float branches = 0.70 + 0.30 * abs(fract(below_tip / (0.17 * tallest)) * 2.0 - 1.0);
        inside = max(inside, min(below_tip * 0.26 * branches, 0.42 * spacing) - abs(x - trunk));
    }
    return inside;
}

vec3 hills(vec3 behind, vec2 p, float softness, float rain) {
    if (p.y > HIGHEST_HILL + softness) return behind;
    float far_top = FAR_HILLS * ridge(p.x, 11), near_top = NEAR_HILLS * ridge(p.x + 1.7, 31);
    float above_ground = p.y - near_top, inside = -above_ground;
    if (softness > SHARP) inside += 0.4 * HIGHEST_TREE * grove(p.x, TREES + 2);
    else if (abs(above_ground) < HIGHEST_TREE)
        inside = max(inside, max(inside_spruces(p.x, above_ground, 0.016, HIGHEST_TREE, TREES), inside_spruces(p.x, above_ground, 0.009, 0.030, TREES + 10)));
    float far = smoothstep(-softness, softness, far_top - p.y), near = smoothstep(-softness, softness, inside);
    float far_mist = 0.75 - 0.75 * smoothstep(0.1 * far_top, 0.7 * far_top, p.y), near_mist = 0.45 - 0.45 * smoothstep(0.0, near_top, p.y);
    vec3 far_color = wash(mix(vec3(0.040, 0.054, 0.068), vec3(0.105, 0.128, 0.150), far_mist), mix(0.42, 0.16, far_mist));
    vec3 near_color = wash(mix(vec3(0.014, 0.020, 0.026), vec3(0.055, 0.068, 0.080), near_mist), mix(0.72, 0.40, near_mist));
    behind = mix(behind, far_color, far * (1.0 - 0.75 * rain));
    return mix(behind, near_color, near * (1.0 - 0.35 * rain));
}

vec3 lamp_halos(vec2 p) {
    float light = 0.0;
    for (int i = 0; i < LAMPS; i++) {
        vec2 d = p - LAMP[i].place;
        float r2 = dot(d, d);
        light += LAMP[i].light * (0.000024 / (r2 + 0.000009) + 0.00065 / (r2 + 0.006));
    }
    return param_lamps * light;
}

vec3 lamp_reflections(vec2 seen, vec2 blur) {
    const float LAMP_HEIGHT = 0.028;
    float light = 0.0;
    for (int i = 0; i < LAMPS; i++) {
        float d = (seen.x - LAMP[i].place.x) / blur.x;
        light += LAMP[i].light * (exp(-0.5 * d * d) + 0.05 / (1.0 + 0.05 * d * d));
    }
    return param_lamps * light * exp(-abs(seen.y - LAMP_HEIGHT) / blur.y);
}
