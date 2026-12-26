layout(location = 0) out vec3 place;

void main() {
    const float REACH = 0.055;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    Branch b = branch(gl_InstanceIndex, iChannel0);
    float cells = seen_cells(b);
    if (cells <= 0.05) return;
    vec2 start = on_window(b, b.base), end = on_window(b, in_panel(b, cells));
    vec2 along = normalize(end - start), normal = vec2(-along.y, along.x);
    vec2 corner = vec2(gl_VertexIndex >> 1, float(gl_VertexIndex & 1) * 2.0 - 1.0);
    float half_length = 0.5 * distance(start, end) + REACH;
    place = vec3(corner.x * 2.0 - 1.0, corner.y, min(cells / 12.0, 1.0) * remaining(b, b.base));
    vec2 p = 0.5 * (start + end) + along * place.x * half_length + normal * corner.y * REACH;
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
