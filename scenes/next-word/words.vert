layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 ink;
layout(location = 2) flat out int word;
layout(location = 3) flat out float pixels_of_an_em;

const int WRITTEN = 16;
const float HALF_CELL_IN_EMS = 0.7;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    bool written = gl_InstanceIndex < WRITTEN;
    int tokens_ago = written ? WRITTEN - 1 - gl_InstanceIndex : 0;
    int number = written ? 0 : gl_InstanceIndex - WRITTEN + 1;
    Label label = label_from(iChannel0, earlier_token(tokens_ago), number);
    float size = mix(label.sizes.x, label.sizes.y, choice());
    if (size <= 0.0) return;
    vec2 middle = place_ahead(float(label.column) - float(tokens_ago), mix(label.heights.x, label.heights.y, choice()));
    float shown = 1.0, age = 0.0;
    if (written) age = float(tokens_ago) + part_of_token();
    else {
        shown = presence(label, size) * (0.65 + 0.35 * size);
        shown *= 1.0 - 0.11 * max(float(label.column) - 1.0 - part_of_token(), 0.0);
    }
    vec3 fresh = mix(mix(param_color, vec3(1.0, 0.97, 0.92), 0.65), param_color * 0.45, iLight);
    vec3 old = mix(mix(param_past, vec3(0.9), 0.35), param_past * 0.7, iLight);
    ink = vec4(mix(old, fresh, exp(-0.35 * age)), shown * mix(0.62, 1.0, exp(-0.35 * age)));
    pixels_of_an_em = em() * size;
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    place = corner * vec2(0.5 * label.width + 0.1, HALF_CELL_IN_EMS);
    word = label.word;
    gl_Position = on_screen(middle + place * pixels_of_an_em);
}
