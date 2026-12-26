layout(location = 0) in vec3 toward;

float line_at(float distance_to, float pixel) { return smoothstep(1.4, 0.4, abs(distance_to) / pixel); }

float construction_lines(vec2 p) {
    float pixel = max(fwidth(p.y), 1e-4), within = step(abs(p.x), 0.5 * row_length() + 1.5);
    float dashes = smoothstep(0.0, 0.06, abs(fract(p.x) - 0.5) - 0.06) + step(abs(fract(p.x) - 0.5), 0.02);
    float edges = line_at(abs(p.y) - param_swing, pixel) * 0.45;
    return within * max(line_at(p.y, pixel) * dashes, edges);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    float height = camera().place.y;
    vec2 p = camera().place.xz + toward.xz * height / max(-toward.y, 0.05);
    vec3 color = mix(encoded(light_on_floor(p)), mix(PAPER, param_color, 0.32 * param_traces * construction_lines(p)), iLight);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
