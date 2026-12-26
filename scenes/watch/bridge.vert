layout(location = 0) out vec2 place;
layout(location = 1) flat out vec3 lamp_now;

void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    place = mix(vec2(0.30, -1.9), vec2(6.0, 1.9), corner);
    lamp_now = lamp();
    gl_Position = on_screen(place);
}
