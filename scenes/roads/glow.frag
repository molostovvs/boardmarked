layout(location = 0) in vec4 ink;
layout(location = 1) in vec2 across;
layout(location = 0) out vec4 color;

void main() {
    float near = 1.0 - max(abs(across.x) - across.y, 0.0) / (GLOW_REACH * pixels_of_1440());
    color = vec4(ink.rgb * ink.a * near * near * near, 0.0);
}
