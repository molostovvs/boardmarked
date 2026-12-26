const vec3 ZENITH = vec3(0.012, 0.017, 0.034), LOW_SKY = vec3(0.042, 0.068, 0.088);
const vec3 FAR_HILLS = vec3(0.023, 0.036, 0.045), NEAR_HILLS = vec3(0.006, 0.009, 0.013);
const float CURTAIN_LIGHT = 0.80, GLOW_LIGHT = 0.16, STAR_CELL = 74.0;
const float SHORE = HORIZON - 0.065, STRETCH_BY_RIPPLES = 4.5;
const vec3 SHORE_MIST = vec3(0.026, 0.042, 0.048);
const vec3 WATER_TINT = vec3(0.48, 0.58, 0.60);

float smooth_noise(float x, int row) {
    float f = fract(x);
    int column = int(floor(x));
    return mix(hash(ivec2(column, row)), hash(ivec2(column + 1, row)), f * f * (3.0 - 2.0 * f));
}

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

vec3 lights(vec2 p) {
    vec2 uv = vec2(p.x * iResolution.y / iResolution.x, p.y) * 0.5 + 0.5;
    return (texture(iChannel1, uv).rgb * GLOW_LIGHT + texture(iChannel0, uv).rgb * CURTAIN_LIGHT) * param_brightness;
}

vec3 blurred_lights(vec2 p, float reach) {
    vec3 sum = vec3(0.0);
    for (int i = -4; i <= 4; i++) sum += lights(p + vec2(0.0, 0.25 * reach * float(i)));
    return sum / 9.0;
}

vec3 sky(float y, vec3 light) {
    vec3 night = mix(ZENITH, LOW_SKY, exp(-2.6 * max(y - HORIZON, 0.0)));
    return night + light / (1.0 + 0.9 * max(light.g, light.b));
}

vec3 land(vec3 behind, vec2 p, float softness) {
    if (p.y > HORIZON + 0.25) return behind;
    float hills = smoothstep(-softness, softness, far_ridge(p.x) - p.y);
    float ground = near_ground(p.x);
    float forest = max(spruces(p.x, p.y - ground, 0.017, 0.050, 31), spruces(p.x, p.y - ground, 0.010, 0.030, 41));
    return mix(mix(behind, FAR_HILLS, hills), NEAR_HILLS, smoothstep(-0.5 * softness, 0.5 * softness, max(forest, ground - p.y)));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float unit = iResolution.y / 1440.0, pixel = 2.0 / iResolution.y, depth = SHORE - p.y;
    vec3 color;
    if (depth < 0.0) {
        color = sky(p.y, lights(p));
        color += 0.55 * vec3(0.80, 0.88, 1.0) * stars(fragCoord / unit) * smoothstep(0.1, 0.7, p.y - HORIZON);
        color = land(color, p, pixel);
    } else {
        vec3 light = blurred_lights(vec2(p.x, SHORE + STRETCH_BY_RIPPLES * depth), 0.05 + 0.8 * depth);
        color = land(sky(SHORE + depth, light), vec2(p.x, SHORE + 1.7 * depth), pixel + 0.55 * depth);
        color *= WATER_TINT * smoothstep(-0.02, 0.05, depth);
    }
    color += SHORE_MIST * exp(-abs(depth) / 0.010) * (0.4 + 0.6 * smooth_noise(p.x * 1.7, 51));
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
