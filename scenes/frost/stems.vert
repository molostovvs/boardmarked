#include "light.glsl"
layout(location = 0) out vec2 place;
layout(location = 1) out float light;
layout(location = 2) flat out vec4 shape;
layout(location = 3) flat out float fresh;

const int PIECES = 6;
const float PLATE_PIXELS = 14.0;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    Branch b = branch(gl_InstanceIndex, iChannel0);
    float cells = seen_cells(b);
    if (cells <= 0.05) return;
    float margin = soft_end() / PIXELS_PER_CELL;
    float here = mix(-margin, cells + margin, float(gl_VertexIndex >> 1) / float(PIECES));
    vec2 along = direction_on_window(b, here), normal = vec2(-along.y, along.x);
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    vec2 panel = in_panel(b, here);
    float remains = remaining(b, panel), half_width = 0.5 * WIDTHS[b.kind];
    float plate = b.kind == FEATHER ? PLATE_PIXELS * smoothstep(0.0, 30.0, cells) : 0.0;
    vec2 p = on_window(b, panel);
    shape = vec4(cells * PIXELS_PER_CELL, half_width, dot(normal, LIT_SIDE), plate);
    light = light_of(b, along, p) * remains;
    fresh = fresh_tip(b);
    place = vec2(here * PIXELS_PER_CELL, side * max(half_width + 4.0 * soft_end(), plate));
    p += normal * place.y / 720.0;
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
