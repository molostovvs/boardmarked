void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, quarter = 0.25 / iResolution.xy;
    vec2 sum = texture(iChannel0, uv + quarter).rg + texture(iChannel0, uv - quarter).rg
        + texture(iChannel0, uv + vec2(quarter.x, -quarter.y)).rg + texture(iChannel0, uv + vec2(-quarter.x, quarter.y)).rg;
    fragColor = vec4(0.25 * sum, 0.0, 1.0);
}
