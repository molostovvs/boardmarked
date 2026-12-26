const int STEPS = 7;
const float MIST = 3.2, MIST_HEIGHT = 0.05, THICK_ENOUGH = 0.04, MIST_AT_THE_SURFACE = 0.067;
const float FARTHEST_WITH_NARROW_STRIPS = 12.0;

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
