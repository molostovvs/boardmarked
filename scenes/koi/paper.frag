void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 pixel = fragCoord * 1440.0 / iResolution.y;
    float grain = noise(pixel * vec2(0.55, 0.75)) - 0.5, fibre = noise(turned(pixel, 0.5) * vec2(0.035, 0.7)) - 0.5;
    float other = noise(turned(pixel, -0.9) * vec2(0.03, 0.6)) - 0.5;
    fragColor = vec4((0.022 * grain + 0.020 * fibre + 0.018 * other) / MOST_ROUGHNESS + 0.5, 0.0, 0.0, 1.0);
}
