layout(location = 0) out vec4 color;

const float GOLDEN_ANGLE = 2.3999632, REACH = 0.055, SOFT_LIMIT = 0.9;
const int TAPS = 24;

void main() {
    vec2 center = gl_FragCoord.xy / iResolution.xy, aspect = vec2(iResolution.y / iResolution.x, 1.0);
    float sum = 0.0, weights = 0.0;
    for (int i = 0; i < TAPS; i++) {
        float n = float(i) + 0.5, r = sqrt(n / float(TAPS)), weight = exp(-3.0 * r * r);
        vec2 way = vec2(cos(n * GOLDEN_ANGLE), sin(n * GOLDEN_ANGLE)) * r * REACH;
        sum += weight * texture(iChannel0, center + way * aspect).r;
        weights += weight;
    }
    float light = sum / weights, glow = 4.5 * light * sqrt(light);
    color = vec4(glow / (1.0 + SOFT_LIMIT * glow));
}
