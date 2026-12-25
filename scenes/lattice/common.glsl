const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const float CELL = 4.0, FOCAL_LENGTH = 1.4, HALF_CUBE = 0.9, RADIUS_AROUND_CUBE = 1.6, FARTHEST = 22.0;
const int LAYERS = 6, LAYERS_UNTIL_THE_LATTICE_REPEATS = 24;

struct Cell { bool visible; float random; vec3 center; vec3 color; };
struct Slopes { float left; float right; float up; };

mat2 rotation(float angle) {
    float c = cos(angle), s = sin(angle);
    return mat2(c, -s, s, c);
}

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

float camera_z() { return CELL * float(LAYERS_UNTIL_THE_LATTICE_REPEATS) * iTime / LOOP_SECONDS; }

float yaw() { return 0.12 * sin(3.0 * loop_angle() + 0.9); }

float roll() { return 0.08 * sin(2.0 * loop_angle() + 0.4) + 0.08; }

vec3 to_camera(vec3 p) {
    p.xz = rotation(yaw()) * p.xz;
    p.xy = rotation(roll()) * p.xy;
    return p;
}

vec3 palette(float hue) {
    vec3 c = 0.5 + 0.5 * cos(TAU * (hue + vec3(0.0, 0.33, 0.67)));
    return mix(vec3(dot(c, vec3(0.3, 0.55, 0.15))), c, 0.75);
}

Slopes screen_edges_seen_from_the_turned_camera(float aspect) {
    float s = sin(yaw()), c = cos(yaw()), tilt = abs(sin(roll()));
    float half_width = aspect + tilt, half_height = 1.0 + aspect * tilt;
    return Slopes((-c * half_width - s * FOCAL_LENGTH) / (c * FOCAL_LENGTH - s * half_width),
        (c * half_width - s * FOCAL_LENGTH) / (c * FOCAL_LENGTH + s * half_width),
        half_height / (c * FOCAL_LENGTH - abs(s) * half_width));
}

bool is_on_screen(vec3 center, float aspect) {
    float widest_depth = max(center.z, 0.0) + RADIUS_AROUND_CUBE;
    vec2 reach = vec2(aspect, 1.0) * widest_depth / FOCAL_LENGTH + 1.3 * RADIUS_AROUND_CUBE;
    return center.z > -RADIUS_AROUND_CUBE && all(lessThan(abs(center.xy), reach));
}

float random_of_repeating_lattice(ivec3 place) {
    vec3 repeating = vec3(place.xy, place.z % LAYERS_UNTIL_THE_LATTICE_REPEATS);
    return fract(sin(dot(repeating, vec3(12.9, 78.2, 37.7))) * 43758.5);
}

Cell nth_cell_from_near_to_far(int n) {
    Cell cell;
    cell.visible = false;
    float aspect = iResolution.x / iResolution.y;
    Slopes edge = screen_edges_seen_from_the_turned_camera(aspect);
    int nearest_layer = int(camera_z() / CELL);
    for (int layer = nearest_layer; layer < nearest_layer + LAYERS; layer++) {
        float depth = CELL * (float(layer) + 0.5) - camera_z(), widest_depth = max(depth, 0.0) + RADIUS_AROUND_CUBE;
        int first_column = int(floor((edge.left * widest_depth - RADIUS_AROUND_CUBE) / CELL));
        int last_column = int(floor((edge.right * widest_depth + RADIUS_AROUND_CUBE) / CELL));
        int first_row = int(floor((-edge.up * widest_depth - RADIUS_AROUND_CUBE) / CELL));
        int columns = last_column - first_column + 1, rows = -2 * first_row;
        if (n >= columns * rows) { n -= columns * rows; continue; }

        ivec3 place = ivec3(first_column + n % columns, first_row + n / columns, layer);
        cell.center = to_camera(vec3(CELL * (vec2(place.xy) + 0.5), depth));
        cell.visible = is_on_screen(cell.center, aspect);
        cell.random = random_of_repeating_lattice(place);
        float hue = 0.17 + 0.06 * sin(loop_angle()) + param_colors * (cell.random - 0.5 + 0.022 * depth);
        float dark_when_the_layer_appears = smoothstep(FARTHEST, 0.45 * FARTHEST, depth);
        cell.color = palette(hue) * dark_when_the_layer_appears;
        return cell;
    }
    return cell;
}

float fog(float z) { return exp(-0.09 * z) * smoothstep(0.5, 3.0, z); }
