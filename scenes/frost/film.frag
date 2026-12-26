const mat2 TILTED = mat2(0.80, 0.60, -0.60, 0.80);

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 pane = on_pane((2.0 * fragCoord - iResolution.xy) / iResolution.y);
    float patches = 0.5 * noise(TILTED * pane * 5.0) + 0.3 * noise(pane * TILTED * 11.0 + 20.0) + 0.2 * noise(TILTED * pane * 31.0);
    float below_edge = upper_edge(pane.x) - pane.y;
    float cover = 0.86 * smoothstep(-0.55, 0.65, below_edge + 0.7 * (patches - 0.5)), birth = 0.36 * patches + 0.24 * (pane.y + 1.0);
    fragColor = vec4(cover, birth, smoothstep(-0.35, 0.9, below_edge), 1.0);
}
