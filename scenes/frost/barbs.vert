#include "light.glsl"
layout(location = 0) out vec2 place;
layout(location = 1) out float light;
layout(location = 2) flat out vec4 shape;
layout(location = 3) flat out float fresh;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    Branch b = branch(CURVED_BRANCHES + gl_InstanceIndex, iChannel0);
    float cells = seen_cells(b);
    if (cells <= 0.05) return;
    vec2 along = direction_on_window(b, 0.0), normal = vec2(-along.y, along.x);
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0, end = float(gl_VertexIndex >> 1);
    vec2 p = on_window(b, b.base);
    float length_pixels = cells * PIXELS_PER_CELL, half_width = 0.5 * WIDTHS[b.kind];
    shape = vec4(length_pixels, half_width, dot(normal, LIT_SIDE), 0.0);
    float remains = remaining(b, b.base);
    light = light_of(b, along, p) * remains;
    fresh = fresh_tip(b);
    place = vec2(mix(-soft_end(), length_pixels + soft_end(), end), side * (half_width + 2.0 * soft_end()));
    p += (along * place.x + normal * place.y) / 720.0;
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
