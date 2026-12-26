const vec3 PAPER = vec3(0.972, 0.965, 0.948);
const vec3 HIGH_SKY = vec3(0.855, 0.903, 0.932), DAWN = vec3(0.986, 0.930, 0.870);
const vec3 FAR_HILLS_WASH = vec3(0.720, 0.790, 0.825), NEAR_HILLS_WASH = vec3(0.555, 0.640, 0.655);
const vec3 LAKE_WASH = vec3(0.930, 0.958, 0.966);
const vec2 PLACE_OF_SUNRISE = vec2(1.05, HORIZON);
const float PIGMENT = 2.15, THINNER_WHERE_MANY_LAYERS = 1.5;

vec3 morning_sky(vec2 p, float blotch) {
    vec2 from_sunrise = (p - PLACE_OF_SUNRISE) * vec2(0.50, 1.35);
    float height = clamp((p.y - HORIZON) / (1.0 - HORIZON), 0.0, 1.0);
    vec3 blue = mix(PAPER, HIGH_SKY, smoothstep(0.10, 0.85, height + 0.45 * blotch));
    return mix(blue, DAWN, exp(-dot(from_sunrise, from_sunrise)) * (0.95 - 0.8 * blotch));
}

vec3 wash(vec3 light, float blotch) {
    float amount = max(light.r, max(light.g, light.b));
    vec3 hue = light / max(amount, 1e-4);
    float pigment = amount * (1.0 + 0.9 * blotch) / (1.0 + THINNER_WHERE_MANY_LAYERS * amount);
    return exp(-PIGMENT * pigment * (1.0 - 0.72 * hue));
}
