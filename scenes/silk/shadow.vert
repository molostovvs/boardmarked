layout(location = 0) out vec2 across_and_strength;

const float PIECES = 32.0, REACH = 0.85, BELOW_CLOTH = 0.45;

void main() {
    float edge = (gl_VertexIndex & 1) == 0 ? -REACH : REACH, progress = float(gl_VertexIndex >> 1) / PIECES;
    float along = mix(FIRST_SEEN - 0.1, LAST_SEEN, progress * progress);
    vec2 place = on_ground(along, edge);
    across_and_strength = vec2(edge, iLight * clear_air(along));
    gl_Position = iLight > 0.0 ? on_screen(seen(vec3(place.x, -BELOW_CLOTH, place.y)).pixel) : vec4(0.0, 0.0, 0.0, 1.0);
}
