float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

vec3 water(vec2 p, vec2 slope) {
    float day = TAU * iTime / LOOP_SECONDS;
    float pool = light_pool(p);
    vec3 color = mix(DEEP_WATER, HIGH_WATER, pool * smoothstep(-2.4, 1.6, p.y + 0.3 * p.x));
    vec2 ripple = vec2(0.10 * noise(p * 5.0 + 3.0 * sin(7.0 * day)), 6.0 * sin(5.0 * day));
    vec2 seen_through = p + 0.006 * vec2(noise(p * 4.0 + 9.0 * sin(9.0 * day)), noise(p * 4.0 + 50.0 + 9.0 * cos(8.0 * day))) + 0.012 * slope;
    vec2 uv = vec2(seen_through.x * iResolution.y / iResolution.x, seen_through.y) * 0.5 + 0.5;
    vec3 bottom = texture(iChannel2, uv).rgb * (1.0 - texture(iChannel1, uv).a);
    color += bottom * param_clearness * 0.66 * smoothstep(0.43, 0.90, pool);
    float sheen = noise(p * vec2(1.3, 8.0) + ripple) * noise(p * vec2(2.9, 21.0) - ripple + 11.0);
    color += vec3(0.034, 0.046, 0.050) * sheen * smoothstep(0.35, 0.8, pool);
    float glint = dot(slope, normalize(vec2(0.35, 0.94)));
    return color + vec3(0.50, 0.62, 0.64) * (0.22 * max(glint, 0.0) - 0.03 * max(-glint, 0.0));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color = water(p, texture(iChannel0, fragCoord / iResolution.xy).xy);
    if (iLight > 0.0) color = mix(color, paper(iChannel3, fragCoord), iLight);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
