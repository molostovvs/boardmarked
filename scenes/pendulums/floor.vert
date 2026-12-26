layout(location = 0) out vec3 toward;

void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0;
    Camera c = camera();
    toward = c.forward * FOCAL_LENGTH + c.right * corner.x * aspect() + c.up * corner.y;
    gl_Position = vec4(corner, 0.0, 1.0);
}
