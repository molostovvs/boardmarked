const float GOLDEN_ANGLE = 2.3999632, REACH = 0.014;
const int TAPS = 20;

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 center = fragCoord / iResolution.xy, aspect = vec2(iResolution.y / iResolution.x, 1.0);
    vec2 sum = vec2(0.0);
    float weights = 0.0;
    for (int i = 0; i < TAPS; i++) {
        float n = float(i) + 0.5, r = sqrt(n / float(TAPS)), weight = exp(-2.0 * r * r);
        sum += weight * texture(iChannel0, center + vec2(cos(n * GOLDEN_ANGLE), sin(n * GOLDEN_ANGLE)) * r * REACH * aspect).rg;
        weights += weight;
    }
    fragColor = vec4(sum / weights, 0.0, 1.0);
}
