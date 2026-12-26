layout(location = 0) in vec2 across_along;
layout(location = 1) flat in float length_pixels;
layout(location = 2) in float half_width;
layout(location = 3) in vec3 light;
layout(location = 0) out vec4 color;

const float GLOW_REACH = 4.0;

void main() {
    float to_nearest_end = min(across_along.y, length_pixels - across_along.y);
    vec2 from_line = vec2(across_along.x, min(to_nearest_end, 0.0)) / half_width;
    float d2 = dot(from_line, from_line), window = max(1.0 - d2 / (GLOW_REACH * GLOW_REACH), 0.0);
    float share_where_three_edges_meet = mix(0.45, 1.0, clamp(to_nearest_end / (3.0 * half_width), 0.0, 1.0));
    float glow = window * window / (1.0 + 1.5 * d2) * share_where_three_edges_meet;
    vec3 white_core = vec3(0.25 * glow * glow * dot(light, vec3(0.33)));
    color = vec4(glow * (light + white_core), 1.0);
}
