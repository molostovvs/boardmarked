const int STEPS = 48;
const float INSIDE_HORIZON = 0.6, FAR_BEHIND = -0.2;

vec2 slope(vec2 path) { return vec2(path.y, path.x * (3.0 * path.x - 1.0)); }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    float impact = max(impact_of_row(uv.y), 1e-3), start = 1.0 / VIEWER_DISTANCE;
    float step_angle = uv.x * LARGEST_ANGLE / float(STEPS);
    vec2 path = vec2(start, sqrt(max(1.0 / (impact * impact) - start * start * (1.0 - 2.0 * start), 0.0)));
    for (int i = 0; i < STEPS; i++) {
        vec2 k1 = slope(path), k2 = slope(path + 0.5 * step_angle * k1);
        vec2 k3 = slope(path + 0.5 * step_angle * k2), k4 = slope(path + step_angle * k3);
        path += step_angle / 6.0 * (k1 + 2.0 * k2 + 2.0 * k3 + k4);
        if (path.x > INSIDE_HORIZON || path.x < FAR_BEHIND) break;
    }
    fragColor = vec4(clamp(path.x, FAR_BEHIND, INSIDE_HORIZON), 0.0, 0.0, 1.0);
}
