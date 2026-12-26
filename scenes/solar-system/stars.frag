layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 shine;
layout(location = 0) out vec4 color;

void main() {
    float inside = max(1.0 - dot(corner, corner), 0.0);
    color = shine * inside * inside;
}
