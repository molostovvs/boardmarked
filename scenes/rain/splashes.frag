layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 light;
layout(location = 0) out vec4 color;

void main() { color = light * max(1.0 - dot(corner, corner), 0.0); }
