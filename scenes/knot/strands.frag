layout(location = 0) in float pixels_from_middle;
layout(location = 1) in float light;
layout(location = 2) in float ink;
layout(location = 3) in float half_width;
layout(location = 0) out vec4 color;

void main() {
    float line = smoothstep(half_width, 0.2, abs(pixels_from_middle));
    color = vec4(param_color * light * line, ink * line);
}
