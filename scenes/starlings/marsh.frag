const float FAR_SHORE = HORIZON, STRETCH_BY_RIPPLES = 3.2;
const vec3 FAR_TREES = vec3(0.055, 0.055, 0.068), FAR_TREES_IN_MIST = vec3(0.700, 0.715, 0.730);

float tree_line(float x) {
    float woods = smoothstep(0.35, 0.75, noise(vec2(x * 1.3, 11.0)));
    return FAR_SHORE + 0.006 + woods * (0.022 + 0.020 * noise(vec2(x * 9.0, 12.0)) + 0.010 * noise(vec2(x * 34.0, 13.0)) + 0.005 * noise(vec2(x * 110.0, 14.0)));
}

vec3 sky(vec2 p) { return texture(iChannel0, vec2(p.x * iResolution.y / iResolution.x, p.y) * 0.5 + 0.5).rgb; }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float pixel = 2.0 / iResolution.y, depth = FAR_SHORE - p.y;
    vec3 trees = mix(FAR_TREES, FAR_TREES_IN_MIST, iLight);
    vec3 color;
    if (depth < 0.0) {
        color = sky(p);
        if (depth > -0.08) color = mix(color, trees, smoothstep(-pixel, pixel, tree_line(p.x) - p.y));
    } else {
        float ripple = noise(vec2(p.x * 9.0, depth * 260.0 / (0.3 + 4.0 * depth) + 3.0 * sin(turns(12) + 4.0 * p.x))) - 0.5;
        float mirrored = FAR_SHORE + STRETCH_BY_RIPPLES * depth * (1.0 + 0.35 * ripple);
        color = sky(vec2(p.x, mirrored)) * mix(0.72, 0.965, iLight);
        float shade = smoothstep(-0.02, 0.03, tree_line(p.x) - FAR_SHORE - 1.6 * depth * (1.0 + ripple));
        color = mix(color, trees, 0.75 * shade);
    }
    float mist_reach = depth < 0.0 ? 0.030 : 0.050;
    float mist = exp(-abs(depth) / mist_reach) * (0.25 + 0.75 * noise(vec2(p.x * 1.1 + sin(turns(3)), 51.0)));
    color = mix(color, sky(vec2(p.x, FAR_SHORE + 0.06)), 0.55 * mist);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
