layout(location = 0) out vec2 plane;
layout(location = 1) flat out vec3 axis;

void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0;
    plane = plane_from_screen(corner * vec2(iResolution.x / iResolution.y, 1.0));
    axis = disk_axis();
    gl_Position = vec4(corner, 0.0, 1.0);
}
