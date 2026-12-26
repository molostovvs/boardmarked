layout(location = 0) in float across;
layout(location = 1) flat in vec4 stroke;
layout(location = 0) out vec4 color;

void main() { color = stroke * clamp(0.6 * line_scale() + 0.5 - abs(across), 0.0, 1.0); }
