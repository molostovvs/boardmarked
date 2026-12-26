#include "morning.glsl"

const vec3 ZENITH = vec3(0.012, 0.017, 0.034), LOW_SKY = vec3(0.042, 0.068, 0.088);
const vec3 FAR_HILLS = vec3(0.023, 0.036, 0.045), NEAR_HILLS = vec3(0.006, 0.009, 0.013);
const float CURTAIN_LIGHT = 0.80, GLOW_LIGHT = 0.16;
const float STRETCH_BY_RIPPLES = 4.5;
const vec3 SHORE_MIST = vec3(0.026, 0.042, 0.048);
const vec3 WATER_TINT = vec3(0.48, 0.58, 0.60);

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

struct Landscape { float hills, near_hills, star, tooth, blotch; };

Landscape landscape_at(vec2 fragCoord) {
    vec4 fine = texelFetch(iChannel2, ivec2(fragCoord), 0);
    return Landscape(fine.r, fine.g, fine.b, fine.a - 0.5, texture(iChannel3, fragCoord / iResolution.xy).r);
}

vec3 night(vec2 p, float depth, vec3 light, Landscape land) {
    vec3 color = sky(depth < 0.0 ? p.y : SHORE + depth, light) + 0.55 * vec3(0.80, 0.88, 1.0) * land.star;
    color = mix(mix(color, FAR_HILLS, land.hills), NEAR_HILLS, land.near_hills);
    if (depth >= 0.0) color *= WATER_TINT * smoothstep(-0.02, 0.05, depth);
    return color + SHORE_MIST * exp(-abs(depth) / 0.010) * (0.4 + 0.6 * smooth_noise(p.x * 1.7, 51));
}

vec3 morning(vec2 p, float depth, vec3 light, Landscape land) {
    bool on_water = depth > 0.0;
    vec3 color = morning_sky(on_water ? vec2(p.x, SHORE + depth) : p, land.blotch) * wash(light, land.blotch);
    float haze = smoothstep(HORIZON + 0.10, HORIZON - 0.05, on_water ? mirrored_in_lake(p).y : p.y);
    color = mix(mix(color, mix(FAR_HILLS_WASH, PAPER, 0.60 * haze), land.hills), NEAR_HILLS_WASH, land.near_hills);
    if (on_water) color = mix(PAPER, color, 0.80) * LAKE_WASH;
    color = mix(color, PAPER, 0.75 * exp(-abs(depth) / 0.012));
    return color * (1.0 + 0.036 * land.tooth);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float depth = SHORE - p.y;
    vec3 light = depth < 0.0 ? lights(p) : blurred_lights(vec2(p.x, SHORE + STRETCH_BY_RIPPLES * depth), 0.05 + 0.8 * depth);
    Landscape land = landscape_at(fragCoord);
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color += (1.0 - iLight) * night(p, depth, light, land);
    if (iLight > 0.0) color += iLight * morning(p, depth, light, land);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
