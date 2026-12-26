#include "plaster.glsl"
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

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    fragColor = vec4(plaster(p) / STEEPEST_PLASTER * 0.5 + 0.5, 0.0, 0.0, 1.0);
}
