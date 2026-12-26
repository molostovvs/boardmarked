layout(location = 0) in vec2 across_and_width;
layout(location = 0) out vec4 color;

const vec3 INK = vec3(0.20, 0.25, 0.42);

void main() {
    float cover = clamp(across_and_width.y + 0.5 - abs(across_and_width.x), 0.0, 1.0);
    color = vec4(INK, 1.0) * cover * 0.62 * iLight;
}
