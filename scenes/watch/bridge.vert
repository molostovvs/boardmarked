layout(location = 0) out vec2 place;

void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    place = mix(vec2(0.30, -1.9), vec2(6.0, 1.9), corner);
    gl_Position = vec4(to_clip(place), 0.0, 1.0);
}
