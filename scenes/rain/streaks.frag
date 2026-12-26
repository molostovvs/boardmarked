layout(location = 0) in float across;
layout(location = 1) in vec4 light;
layout(location = 0) out vec4 color;

void main() { color = light * (1.0 - across * across); }
