void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0;
    float rows = ceil(float(texel_of(layers() + 1, 0) + layers()) / iResolution.x);
    float top = min(rows / iResolution.y, 1.0) * 2.0 - 1.0;
    gl_Position = vec4(corner.x, corner.y < 0.0 ? -1.0 : top * 2.0 + 1.0, 0.0, 1.0);
}
