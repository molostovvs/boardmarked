const float SPOT_SPACING = 0.098, SPOT_RADIUS = 0.082, ROW = 0.080;
const vec3 STEEL = vec3(0.62, 0.67, 0.74);

vec2 last_spot_ground_at(vec2 p) {
    int row = int(floor(p.y / ROW));
    vec2 last = vec2(0.0);
    for (int i = 0; i < 6; i++) {
        int y = row - 1 + i / 2;
        float shift = 0.5 * float(y & 1);
        vec2 spot = vec2(floor(p.x / SPOT_SPACING - shift) + shift + float(i & 1), float(y) + 0.5) * vec2(SPOT_SPACING, ROW);
        if (length(p - spot) < SPOT_RADIUS) last = spot;
    }
    return last;
}

float perlage(vec2 p) {
    vec2 from_spot = p - last_spot_ground_at(p);
    float r = length(from_spot) / SPOT_RADIUS;
    float rings = 0.65 + 0.70 * smooth_noise(r * 24.0);
    return brushed(p, around(from_spot)) * rings * (0.35 + 0.65 * r) * smoothstep(1.0, 0.93, r);
}

float recess(vec2 p) {
    float d = min(length(p - BALANCE) - 1.04, length(p - PLACE[ESCAPE]) - 0.70);
    return min(d, length(p - PALLETS) - 0.42);
}

vec3 metal_plate(vec2 p) {
    float d = recess(p), pixel = world_pixel();
    vec2 lit_from = normalize(lamp().xy - p);
    float sunk = inside(d, pixel);
    float grooves = 0.8 + 0.4 * smooth_noise(dot(p, vec2(-0.33, 0.944)) * 420.0);
    float floor_light = 0.030 + 0.16 * brushed(p, vec2(0.944, 0.33)) * grooves;
    float light = mix(0.020 + 0.21 * perlage(p), 0.6 * floor_light, sunk);
    light *= 1.0 - 0.45 * sunk * exp(min(d, 0.0) / 0.06);
    light += 0.10 * exp(-abs(d) / (1.5 * pixel));
    return STEEL * light * param_contrast;
}

vec3 drawing_paper(vec2 p) {
    float d = recess(p);
    float ink = ink_line(d, 1.1) * 0.55;
    return mix(PAPER, param_color, ink * param_contrast);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = to_world((2.0 * fragCoord - iResolution.xy) / iResolution.y);
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color += (1.0 - iLight) * metal_plate(p);
    if (iLight > 0.0) color += iLight * drawing_paper(p);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
