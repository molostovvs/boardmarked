#include "polish.glsl"
const float SPOT_SPACING = 0.098, SPOT_RADIUS = 0.082, ROW = 0.080;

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

vec2 lamplight_and_steady_light(vec2 p, vec2 along, float strength, float glow) {
    return vec2(strength, glow + strength * glint_of_window(p, along));
}

vec2 perlage(vec2 p, vec2 from_spot) {
    float r = length(from_spot) / SPOT_RADIUS;
    float rings = 0.65 + 0.70 * smooth_noise(r * 24.0);
    return lamplight_and_steady_light(p, around(from_spot), 0.21 * rings * (0.35 + 0.65 * r) * smoothstep(1.0, 0.93, r), 0.020);
}

vec2 floor_of_recess(vec2 p) {
    float grooves = 0.8 + 0.4 * smooth_noise(dot(p, vec2(-0.33, 0.944)) * 420.0);
    return lamplight_and_steady_light(p, GROOVES_OF_RECESS, 0.096 * grooves, 0.018);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = to_world((2.0 * fragCoord - iResolution.xy) / iResolution.y);
    float d = recess(p), pixel = world_pixel(), sunk = inside(d, pixel);
    vec2 from_spot = p - last_spot_ground_at(p);
    vec2 light = mix(perlage(p, from_spot), floor_of_recess(p), sunk) * (1.0 - 0.45 * sunk * exp(min(d, 0.0) / 0.06));
    float rim = 0.10 * exp(-abs(d) / (1.5 * pixel));
    fragColor = packed(Polish(sunk > 0.5 ? GROOVES_OF_RECESS : around(from_spot), light.x, light.y + rim));
}
