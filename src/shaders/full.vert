#version 460
layout(location = 0) out vec2 uv;

const vec2 one_triangle_over_the_screen_uv[] = {{0.0, 0.0}, {2.0, 0.0}, {0.0, 2.0}};

void main() {
    uv = one_triangle_over_the_screen_uv[gl_VertexIndex];
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
