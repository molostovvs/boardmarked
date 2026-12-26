#include "disk.glsl"

const float FRAME_SOFTNESS = 0.017, PIER_HALF_WIDTH = 0.16;
const vec2 PANE = vec2(0.56, 0.60);
const vec3 NIGHT_SHADE = vec3(0.026, 0.032, 0.044), DAY_SHADE = vec3(0.800, 0.824, 0.838);
const vec3 THROUGH_A_LEAF = vec3(0.90, 1.05, 0.72);
const vec2 LIGHT_ACROSS_THE_PLASTER = vec2(0.86, -0.5);

float slope_of_noise(vec2 p, vec2 towards) {
    ivec2 i = ivec2(floor(p));
    vec2 f = fract(p), u = f * f * (3.0 - 2.0 * f), slope = 6.0 * f * (1.0 - f);
    float a = hash(i), b = hash(i + ivec2(1, 0)), c = hash(i + ivec2(0, 1)), d = hash(i + 1);
    return dot(slope * vec2(mix(b - a, d - c, u.y), mix(c - a, d - b, u.x)), towards);
}

float plaster(vec2 p) {
    return slope_of_noise(p * vec2(19.0, 25.0), LIGHT_ACROSS_THE_PLASTER) * 0.6
        + slope_of_noise(p.yx * 83.0 + 7.0, LIGHT_ACROSS_THE_PLASTER.yx) * 0.7
        + slope_of_noise(p * 210.0, LIGHT_ACROSS_THE_PLASTER) * 0.6;
}

float inside(float distance, float softness) { return smoothstep(-softness, softness, distance); }

vec2 on_the_window(vec2 p) {
    float a = TAU * iTime / LOOP_SECONDS;
    float slant = 0.27 + 0.05 * cos(a);
    return vec2(abs(p.x + 0.05 - 0.10 * sin(a)) - PIER_HALF_WIDTH, p.y + slant * p.x + 0.04 - 0.05 * sin(2.0 * a + 0.6));
}

float opening(vec2 q, float softness) {
    return inside(min(q.x, 3.0 * PANE.x - q.x), softness) * inside(1.5 * PANE.y - abs(q.y), softness);
}

float between_the_bars(vec2 q, float softness) {
    vec2 to_bar = abs(fract(vec2(q.x / PANE.x, q.y / PANE.y + 0.5) + 0.5) - 0.5) * PANE;
    return inside(to_bar.x - 0.013, softness) * inside(to_bar.y - 0.010, softness);
}

float passing_clouds() { return 1.0 - 0.30 * smoothstep(0.45, 0.95, changing_noise(iTime, 25.0, 31)); }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, p = vec2((2.0 * uv.x - 1.0) * aspect(), 2.0 * uv.y - 1.0);
    vec2 near = texture(iChannel0, uv).rg, far = texture(iChannel1, uv).rg;
    float through_leaves = (1.0 - 0.94 * near.x) * (1.0 - 0.88 * near.y) * (1.0 - 0.82 * far.x) * (1.0 - 0.76 * far.y);
    float from_outside = 1.0, scattered = 0.75;
    if (param_window) {
        vec2 q = on_the_window(p);
        float softness = FRAME_SOFTNESS * further_from_the_window(p.x);
        from_outside = opening(q, softness) * between_the_bars(q, softness);
        scattered = opening(q, 0.55);
    }
    float sun = passing_clouds() * (1.0 - 0.10 * further_from_the_window(p.x) - 0.10 * abs(p.y + 0.1));
    float light = from_outside * through_leaves * sun, green = from_outside * (1.0 - through_leaves) * sun;
    vec3 shade = mix(NIGHT_SHADE * (0.55 + 0.75 * scattered), DAY_SHADE * (0.955 + 0.055 * scattered), iLight);
    vec3 lit = param_light * mix(param_window ? 0.60 : 0.47, 1.0, iLight);
    vec3 color = mix(shade, lit, light) + green * THROUGH_A_LEAF * mix(0.014, 0.020, iLight);
    color *= 1.0 + plaster(p) * mix(0.030, 0.0085, iLight) * (0.3 + light);
    float grain = hash(ivec2(fragCoord)) - 0.5;
    fragColor = vec4(color + grain * 1.5 / 255.0, 1.0);
}
