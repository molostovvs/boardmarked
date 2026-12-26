#include "ground.glsl"
layout(location = 0) out vec3 place;
layout(location = 1) out float below_edge;
layout(location = 2) out vec2 rock;

const int COLUMNS = 460, ROWS = 140;

vec2 ground_and_gully(int massif, vec2 on_sheet) {
    vec2 half_texel = 0.5 * vec2(SHEETS) / iChannelResolution[1].xy;
    vec2 sheet = vec2(massif % SHEETS.x, massif / SHEETS.x);
    return textureLod(iChannel1, (sheet + clamp(on_sheet, half_texel, 1.0 - half_texel)) / vec2(SHEETS), 0.0).xy;
}

float up_on_screen(int massif, vec2 on_sheet) {
    return HORIZON + (ground_and_gully(massif, on_sheet).x - CAMERA_HEIGHT) * FOCAL_LENGTH / place_on_sheet(massif, on_sheet).y;
}

void main() {
    int massif = gl_InstanceIndex / ROWS, row = gl_InstanceIndex % ROWS, lower = gl_VertexIndex & 1;
    float margin = 2.0 / iResolution.y, row_height = 1.0 / float(ROWS);
    vec2 on_sheet = vec2(float(gl_VertexIndex >> 1) / float(COLUMNS), float(row + lower) * row_height);
    vec2 here = place_on_sheet(massif, on_sheet), ground = ground_and_gully(massif, on_sheet);
    float up = up_on_screen(massif, on_sheet);
    float edge = lower == 0 ? up : up_on_screen(massif, on_sheet - vec2(0.0, row_height));
    float y = lower == 0 ? up + margin : up - margin;
    float reach = 0.03 * MASSIF[massif].roughness;
    below_edge = (edge - y) / margin;
    place = vec3(here.x, ground.x, here.y);
    rock = vec2((ground_and_gully(massif, sheet_of_place(massif, here + TO_LIGHT * reach)).x - ground.x) / reach, ground.y);
    gl_Position = vec4(here.x / here.y * FOCAL_LENGTH * iResolution.y / iResolution.x, y, 0.0, 1.0);
}
