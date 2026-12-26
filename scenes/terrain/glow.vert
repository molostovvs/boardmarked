#include "terrain.glsl"
layout(location = 0) out vec2 light_and_cover;

const float COLUMNS = 108.0, ROWS_PER_STEP = 2.0, USUAL_SPACING = 2.0, EDGE_ON_SPACING = 4.0 * LINE_WIDTH, FACING_THAT_COVERS = 0.45;

void main() {
    Point p = point_of_terrain(float(gl_InstanceIndex + 1 - (gl_VertexIndex & 1)) / COLUMNS, ROWS - ROWS_PER_STEP * float(gl_VertexIndex >> 1));
    float usual_line_spacing = p.line_spacing * USUAL_SPACING / float(param_spacing);
    float share_covered_by_lines = LINE_WIDTH * usual_line_spacing / (usual_line_spacing * usual_line_spacing + EDGE_ON_SPACING * EDGE_ON_SPACING);
    float light = p.line_light * share_covered_by_lines + p.ground_light;
    light_and_cover = vec2(light, smoothstep(0.0, FACING_THAT_COVERS, p.facing));
    gl_Position = vec4(p.screen * 2.0 - 1.0, 0.0, 1.0);
}
