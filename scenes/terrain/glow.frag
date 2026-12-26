layout(location = 0) in vec2 light_and_cover;
layout(location = 0) out vec4 color;

void main() {
    color = light_and_cover.xxxy;
}
