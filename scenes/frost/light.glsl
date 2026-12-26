const float WIDTHS[4] = float[](3.4, 2.6, 1.8, 1.3);
const float LIGHTS[4] = float[](0.66, 0.54, 0.40, 0.27);
const vec2 LIT_SIDE = vec2(-0.6, 0.8);

float glint(vec2 direction) {
    float lamp = PI * 9.0 * iTime / LOOP_SECONDS;
    float facing = dot(direction, vec2(cos(lamp), sin(lamp)));
    return pow(facing * facing, 5.0);
}

float patches(vec2 p) { return 0.35 + 0.65 * value_noise(p * 2.6 + 7.0) + 0.45 * value_noise(p * 9.0 + 31.0); }

float light_of(Branch b, vec2 direction, vec2 p) {
    float own = b.kind <= LIMB ? 1.0 : 0.65 + 0.7 * b.random;
    vec2 edge = vec2(aspect(), 1.0) - abs(p);
    float thickness = mix(1.35, 0.55, smoothstep(0.0, 0.8, min(edge.x, edge.y * 1.3)));
    return LIGHTS[b.kind] * param_ice * own * thickness * patches(p) * (0.75 + 1.0 * glint(direction));
}
