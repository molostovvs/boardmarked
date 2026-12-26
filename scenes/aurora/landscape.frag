const float STAR_CELL = 74.0;

float far_ridge(float x) {
    return HORIZON + 0.015 + 0.085 * smooth_noise(x * 1.1 + 40.0, 11) + 0.030 * smooth_noise(x * 3.7, 12)
        + 0.012 * smooth_noise(x * 13.0, 13) + 0.004 * smooth_noise(x * 41.0, 14);
}

float near_ground(float x) {
    return HORIZON - 0.075 + 0.055 * smooth_noise(x * 0.8 + 7.0, 21) + 0.02 * smooth_noise(x * 2.9, 22);
}

float spruces(float x, float y, float spacing, float tallest, int row) {
    float top = -1.0;
    int middle = int(floor(x / spacing));
    for (int i = middle - 1; i <= middle + 1; i++) {
        float trunk = (float(i) + 0.2 + 0.6 * hash(ivec2(i, row))) * spacing;
        float height = tallest * (0.25 + 0.75 * hash(ivec2(i, row + 1))) * (0.35 + 0.9 * smooth_noise(trunk * 5.0, row + 2));
        float below_tip = height - y;
        float branches = 0.75 + 0.25 * abs(fract(below_tip / (0.14 * tallest)) * 2.0 - 1.0);
        top = max(top, below_tip * 0.24 * branches - abs(x - trunk));
    }
    return top;
}

float stars(vec2 pixel) {
    vec2 cell = floor(pixel / STAR_CELL);
    ivec2 id = ivec2(cell);
    vec2 center = (cell + 0.1 + 0.8 * vec2(hash(id + 500), hash(id + 900))) * STAR_CELL;
    float strength = pow(hash(id + 1300), 6.0);
    vec2 d = pixel - center;
    return strength * exp(-dot(d, d) / 1.6);
}

float tooth_of_paper(vec2 pixel) {
    return 0.6 * smooth_noise_2d(pixel / 2.6, 10000) + 0.4 * smooth_noise_2d(pixel / 6.5, 20000) - 0.5;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y, seen = p.y < SHORE ? mirrored_in_lake(p) : p;
    vec2 pixel_at_1440 = fragCoord * 1440.0 / iResolution.y;
    float softness = 2.0 / iResolution.y + 0.55 * max(SHORE - p.y, 0.0), hills = 0.0, near_hills = 0.0;
    if (seen.y < HORIZON + 0.25) {
        float ground = near_ground(seen.x), above_ground = seen.y - ground;
        float forest = max(spruces(seen.x, above_ground, 0.017, 0.050, 31), spruces(seen.x, above_ground, 0.010, 0.030, 41));
        hills = smoothstep(-softness, softness, far_ridge(seen.x) - seen.y);
        near_hills = smoothstep(-0.5 * softness, 0.5 * softness, max(forest, -above_ground));
    }
    float star = p.y < SHORE ? 0.0 : stars(pixel_at_1440) * smoothstep(0.1, 0.7, p.y - HORIZON);
    fragColor = vec4(hills, near_hills, star, tooth_of_paper(pixel_at_1440) + 0.5);
}
