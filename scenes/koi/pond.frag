float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

vec3 water(vec2 p, vec2 slope) {
    float day = TAU * iTime / LOOP_SECONDS;
    vec2 drift = vec2(sin(3.0 * day), cos(2.0 * day));
    float murk = 0.65 * noise(p * vec2(0.9, 1.3) + 2.0 * drift + 7.0) + 0.35 * noise(p * vec2(2.1, 2.9) - 3.0 * drift + 31.0);
    float high = smoothstep(-1.6, 1.5, p.y + 0.35 * p.x) * (0.35 + 0.9 * murk);
    vec3 color = mix(DEEP_WATER, HIGH_WATER, high);
    float glint = dot(slope, normalize(vec2(0.35, 0.94)));
    return color + vec3(0.50, 0.62, 0.64) * (0.16 * max(glint, 0.0) - 0.03 * max(-glint, 0.0));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color = water(p, texture(iChannel0, fragCoord / iResolution.xy).xy);
    if (iLight > 0.0) color = mix(color, paper(fragCoord * 1440.0 / iResolution.y), iLight);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
