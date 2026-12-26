#include "ground.glsl"
layout(location = 0) out vec3 place;
layout(location = 1) out float below_edge;
layout(location = 2) out vec2 rock;
layout(location = 3) out vec2 veil;

const int MOST_COLUMNS = 384, PIXELS_OF_A_COLUMN = 6;
const int FIRST_ROW[MASSIFS + 1] = int[](0, 48, 96, 160, 220, 310, 470, 530, 660);
const int STEPS = 7;
const float MIST = 3.2, MIST_HEIGHT = 0.05, THICK_ENOUGH = 0.04, MIST_AT_THE_SURFACE = 0.067;
const float FULL = 0.5, OVERLAP = 0.5;

vec2 ground_and_gully(int massif, vec2 on_sheet) { return textureLod(iChannel1, texture_of_sheet(massif, on_sheet, iChannelResolution[1].xy), 0.0).xy; }

float up_on_screen(float height, vec2 place) { return HORIZON + (height - CAMERA_HEIGHT) * FOCAL_LENGTH / place.y; }

float above_clouds(float height, vec2 on_map) { return height - textureLod(iChannel0, on_map, 0.0).x; }

vec2 lowest_pass_and_logarithm_of_mist_on_the_way_to_the_camera(vec3 place) {
    float way = min(HIGHEST, CAMERA_HEIGHT - 0.01) - place.y;
    if (way <= 0.0) return vec2(1.0, -20.0);
    float below_camera = CAMERA_HEIGHT - place.y, thickest = MIST * way * place.z / below_camera;
    vec2 on_map = map_of_ground(place.xz);
    float lowest = above_clouds(place.y, on_map), mist = 0.0;
    if (lowest < -THICK_ENOUGH) return vec2(lowest, log(thickest * MIST_AT_THE_SURFACE) - lowest / MIST_HEIGHT);
    float thinned_out = pow(place.z / below_camera, -ROWS_THIN_OUT);
    for (int i = 1; i < STEPS; i++) {
        float way_back = float(i) / float(STEPS - 1), y = place.y + way * way_back * way_back;
        on_map.y = row_of_thinned_out(thinned_out * pow(CAMERA_HEIGHT - y, -ROWS_THIN_OUT));
        float above = above_clouds(y, on_map);
        lowest = min(lowest, above);
        mist += way_back * exp(-max(above, 0.0) / MIST_HEIGHT);
    }
    return vec2(lowest, log(thickest * mist * 2.0 / float(STEPS)));
}

void main() {
    int massif = 0, lower = gl_VertexIndex & 1, columns = min(MOST_COLUMNS, int(iResolution.x) / PIXELS_OF_A_COLUMN), column = min(gl_VertexIndex >> 1, columns);
    for (int i = 1; i < MASSIFS; i++) if (gl_InstanceIndex >= FIRST_ROW[i]) massif++;
    int row = gl_InstanceIndex - FIRST_ROW[massif];
    float margin = 2.0 / iResolution.y, row_height = 1.0 / float(FIRST_ROW[massif + 1] - FIRST_ROW[massif]);
    vec2 on_sheet = vec2(float(column) / float(columns), float(row + lower) * row_height), sheet_behind = on_sheet - vec2(0.0, row_height);
    vec2 here = place_on_sheet(massif, on_sheet), behind = place_on_sheet(massif, sheet_behind), ground = ground_and_gully(massif, on_sheet);
    float height_behind = ground_and_gully(massif, sheet_behind).x, up = up_on_screen(ground.x, here), up_behind = up_on_screen(height_behind, behind);
    float y = up;
    below_edge = FULL;
    if (lower == 0 && (row == 0 || up_behind < up)) {
        y = up + margin;
        below_edge = -1.0;
    }
    place = vec3(here.x, ground.x, here.y);
    veil = lowest_pass_and_logarithm_of_mist_on_the_way_to_the_camera(place);
    if (lower == 1) {
        bool is_deep_in_clouds = veil.x < -THICK_ENOUGH && above_clouds(height_behind, map_of_ground(behind)) < -THICK_ENOUGH;
        y = is_deep_in_clouds ? up_behind : up - OVERLAP * margin;
        below_edge = max((up_behind - y) / margin, FULL);
    }
    float reach = 0.03 * MASSIF[massif].roughness;
    rock = vec2((ground_and_gully(massif, sheet_of_place(massif, here + TO_LIGHT * reach)).x - ground.x) / reach, ground.y);
    gl_Position = vec4(here.x / here.y * FOCAL_LENGTH * iResolution.y / iResolution.x, y, 0.0, 1.0);
}
