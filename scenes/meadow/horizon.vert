#include "distance.glsl"
layout(location = 0) out float above_field;

const int COLUMNS = 160;

void main() {
    float x = (float(gl_VertexIndex >> 1) / float(COLUMNS) * 2.0 - 1.0) * aspect(), top = crest(x);
    float y = (gl_VertexIndex & 1) == 0 ? TOP_OF_THE_SMOOTH_FIELD : top + 2.0 / iResolution.y;
    above_field = (y - top) * 0.5 * iResolution.y;
    gl_Position = on_screen(vec2(x, y));
}
