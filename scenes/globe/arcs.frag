layout(location = 0) in float pixels_from_middle;
layout(location = 1) in float along;
layout(location = 2) in float visibility;
layout(location = 3) flat in float head;
layout(location = 0) out vec4 color;

void main() {
    float behind_head = head - along;
    float trail = behind_head < 0.0 ? smoothstep(-0.02, 0.0, behind_head) : exp(-3.0 * behind_head);
    float line = smoothstep(2.2, 0.5, abs(pixels_from_middle)), fade_after_arrival = smoothstep(1.6, 1.1, head);
    color = vec4(param_arc_color * visibility * line * trail * fade_after_arrival, 1.0);
}
