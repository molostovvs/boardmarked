layout(location = 0) in vec2 local;
layout(location = 1) flat in float ink;
layout(location = 0) out vec4 color;

void main() {
    float from_edge = abs(length(local) - 0.985) / fwidth(local.x);
    color = vec4(param_color, 1.0) * ink * smoothstep(1.6, 0.6, from_edge);
}
