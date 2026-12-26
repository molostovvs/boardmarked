void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0;
    gl_Position = iLight > 0.0 ? vec4(corner, 0.0, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}
