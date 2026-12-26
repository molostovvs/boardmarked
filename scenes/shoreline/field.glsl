struct Star { vec2 place; ivec2 units; };

ivec2 numbers(int star, int row) {
    ivec4 bytes = ivec4(texelFetch(iChannel0, ivec2(star, row), 0) * 255.0 + 0.5);
    return bytes.xz * 256 + bytes.yw;
}

vec2 on_screen(ivec2 corner_units) {
    float swept = fract(iTime / LOOP_SECONDS * float(PERIOD.y));
    vec2 units = vec2(corner_units) - vec2(0.0, swept * float(CORNER_UNITS));
    return units / (UNITS_PER_HEIGHT * float(CORNER_UNITS)) * heights_per_field_unit();
}

Star star_at(int index) {
    int swept = int(floor(iTime / LOOP_SECONDS * float(PERIOD.y)));
    ivec2 units = numbers(index, STAR_ROW) - ivec2(PERIOD.x / 2, swept);
    units.y = (units.y + PERIOD.y + PERIOD.y / 2) % PERIOD.y - PERIOD.y / 2;
    units *= CORNER_UNITS;
    return Star(on_screen(units), units);
}

vec4 to_clip(vec2 p) { return vec4(2.0 * p.x / aspect(), 2.0 * (p.y + param_horizon) - 1.0, 0.0, 1.0); }

float random(int seed) {
    uint n = uint(seed) * 747796405u + 2891336453u;
    n = ((n >> ((n >> 28u) + 4u)) ^ n) * 277803737u;
    return float((n >> 22u) ^ n) / 4294967295.0;
}
