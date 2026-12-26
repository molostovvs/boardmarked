layout(location = 0) in float across;
layout(location = 1) in vec4 stroke;
layout(location = 2) flat in float half_width_in_pixels;
layout(location = 0) out vec4 color;

void main() { color = stroke * clamp(half_width_in_pixels + 0.5 - abs(across), 0.0, 1.0); }
