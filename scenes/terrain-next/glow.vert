#include "terrain.glsl"
layout(location = 0) out float light;

const float COLUMNS = 108.0, ROWS_PER_STEP = 2.0, USUAL_SPACING = 2.0;

void main() {
    Point p = point_of_terrain(float(gl_InstanceIndex + 1 - (gl_VertexIndex & 1)) / COLUMNS, ROWS - ROWS_PER_STEP * float(gl_VertexIndex >> 1));
    float usual_line_spacing = p.line_spacing * USUAL_SPACING / float(param_spacing);
    light = p.line_light * LINE_WIDTH / max(usual_line_spacing, 2.0 * LINE_WIDTH) + p.ground_light;
    gl_Position = vec4(p.screen * 2.0 - 1.0, 0.0, 1.0);
}
