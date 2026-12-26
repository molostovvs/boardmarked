layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec3 light;
layout(location = 2) flat in float ink;
layout(location = 0) out vec4 color;

void main() {
    float inside = max(1.0 - dot(corner, corner), 0.0);
    float shape = inside * inside * inside;
    color = vec4(light * shape, ink * shape);
}
