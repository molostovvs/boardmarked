void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y, q = p * 720.0;
    vec2 wobble = vec2(value_noise(q / 13.0), value_noise(q / 13.0 + 70.0));
    float tooth = value_noise(q / 1.6) * 0.6 + value_noise(q / 3.7 + 9.0) * 0.4;
    float cloud = value_noise(p * 7.0) * 0.7 + value_noise(p * 23.0) * 0.3;
    fragColor = vec4(wobble, tooth, cloud);
}
