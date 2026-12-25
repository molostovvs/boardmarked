layout(location = 0) in float across;
layout(location = 1) in float along;
layout(location = 2) in float light;
layout(location = 3) flat in float head;
layout(location = 0) out vec4 color;

void main() {
    float behind = head - along;                    // how long ago the light was here
    float trail = behind < 0.0 ? smoothstep(-0.02, 0.0, behind) : exp(-3.0 * behind);
    float line = smoothstep(2.2, 0.5, abs(across)), ends = smoothstep(1.6, 1.1, head);
    color = vec4(param_arc_color * light * line * trail * ends, 1.0);
}
