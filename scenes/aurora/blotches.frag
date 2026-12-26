float blotches(vec2 p) {
    return 0.55 * smooth_noise_2d(p * 2.1, 7000) + 0.30 * smooth_noise_2d(p * 5.3, 8000) + 0.15 * smooth_noise_2d(p * 13.0, 9000) - 0.5;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    fragColor = vec4(blotches(p.y < SHORE ? mirrored_in_lake(p) : p), 0.0, 0.0, 1.0);
}
