const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const float TRACK_METERS = 13200.0, TRAIN_SPEED = TRACK_METERS / LOOP_SECONDS;
const float HORIZON = -0.34, FOCAL_LENGTH = 4.2, PLAIN = -9.5;

const int LAYERS = 11;
const int MOUNTAINS = 0, FAR_HILLS = 1, HILLS = 2, SLOPES = 3, VALLEY = 4, FIELDS = 5, WOODS = 6, MEADOWS = 7, HEDGES = 8, NEAR_TREES = 9, EMBANKMENT = 10;
const float DISTANCE[LAYERS] = float[](14000.0, 6500.0, 3000.0, 1600.0, 850.0, 430.0, 300.0, 205.0, 130.0, 72.0, 26.0);
const float GROUND[LAYERS] = float[](420.0, 60.0, 22.0, 0.0, -9.0, PLAIN, PLAIN, PLAIN, PLAIN, PLAIN, PLAIN);
const float RELIEF[LAYERS] = float[](1500.0, 430.0, 170.0, 80.0, 32.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
const float WIDTH_OF_HILLS[LAYERS] = float[](4400.0, 2640.0, 1320.0, 880.0, 660.0, 220.0, 220.0, 220.0, 220.0, 220.0, 220.0);
const float FOG_HEIGHT[LAYERS] = float[](330.0, 90.0, 38.0, 19.0, 10.0, 6.5, 6.0, 5.5, 5.0, 4.0, 2.0);
const float FOG_DEPTH[LAYERS] = float[](1.4, 1.7, 2.0, 2.2, 2.2, 1.5, 1.15, 0.85, 0.55, 0.28, 0.05);

const float RIVER = 4400.0, RIVER_HALF_WIDTH = 55.0;
const float LAKE = 10250.0, LAKE_HALF_WIDTH = 300.0, LAKE_LENGTH = 385.0;

const int VILLAGES = 13;
const vec4 VILLAGE[VILLAGES] = vec4[](
    vec4(660.0, 150.0, FIELDS, 0.9), vec4(1500.0, 420.0, SLOPES, 0.6), vec4(2650.0, 120.0, FIELDS, 0.7),
    vec4(3650.0, 300.0, VALLEY, 0.8), vec4(4640.0, 150.0, FIELDS, 0.9), vec4(5300.0, 500.0, SLOPES, 0.6),
    vec4(6950.0, 260.0, VALLEY, 0.7), vec4(7560.0, 170.0, FIELDS, 0.9), vec4(8300.0, 600.0, SLOPES, 0.7),
    vec4(9150.0, 110.0, FIELDS, 0.7), vec4(10250.0, 190.0, FIELDS, 0.9), vec4(11000.0, 300.0, VALLEY, 0.8),
    vec4(12350.0, 120.0, FIELDS, 0.8));
const int CHURCHES = 3;
const float CHURCH[CHURCHES] = float[](690.0, 7520.0, 10310.0);
const int FORESTS = 2;
const vec2 FOREST[FORESTS] = vec2[](vec2(5950.0, 380.0), vec2(11600.0, 260.0));

float aspect() { return iResolution.x / iResolution.y; }

float train() { return TRAIN_SPEED * iTime; }

float screen_per_meter(int layer) { return FOCAL_LENGTH / DISTANCE[layer]; }

float meters_of_motion_blur() { return 0.6 * TRAIN_SPEED * iTimeDelta; }

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

const int ENDLESS = 0;

int around(int cell, int cells) { return (cell + 2 * cells) % cells; }

int around_once(int cell, int cells) { return cell < 0 ? cell + cells : cell >= cells ? cell - cells : cell; }

vec4 hash_of_corners(ivec2 left_low, int columns, int rows) {
    const uvec2 STEP = uvec2(1597334673u, 3812015801u);
    uvec2 low = uvec2(left_low) * STEP;
    uvec2 qx = uvec2(low.x, left_low.x + 1 == columns ? 0u : low.x + STEP.x), qy = uvec2(low.y, left_low.y + 1 == rows ? 0u : low.y + STEP.y);
    uvec4 n = (qx.xyxy ^ qy.xxyy) * 1597334673u;
    n ^= n >> 15;
    return vec4(n * 2246822519u >> 8) / 16777216.0;
}

float between_corners(vec4 corners, vec2 f) {
    f = f * f * (3.0 - 2.0 * f);
    vec2 rows = mix(corners.xz, corners.yw, f.x);
    return mix(rows.x, rows.y, f.y);
}

float along_track(float meters, float cell_meters, int row) {
    int cells = int(round(TRACK_METERS / cell_meters));
    float place = meters / TRACK_METERS * float(cells), left = floor(place), f = place - left;
    int cell = around_once(int(left), cells);
    return mix(hash(ivec2(cell, row)), hash(ivec2(cell + 1 == cells ? 0 : cell + 1, row)), f * f * (3.0 - 2.0 * f));
}

float ridged(float meters, float cell_meters, int row) { return 1.0 - abs(2.0 * along_track(meters, cell_meters, row) - 1.0); }

float from_place(float meters, float place) {
    float d = meters - place;
    return d - TRACK_METERS * round(d / TRACK_METERS);
}

float near_to(float meters, float place, float reach) { return 1.0 - smoothstep(0.55 * reach, reach, abs(from_place(meters, place))); }

float village_at(float meters, int layer) {
    float houses = 0.0;
    for (int i = 0; i < VILLAGES; i++)
        if (int(VILLAGE[i].z) == layer) houses = max(houses, VILLAGE[i].w * near_to(meters, VILLAGE[i].x, VILLAGE[i].y));
    return houses;
}

float forest_at(float meters) {
    float trees = 0.0;
    for (int i = 0; i < FORESTS; i++) trees = max(trees, near_to(meters, FOREST[i].x, FOREST[i].y));
    return trees;
}

float ground(float meters, int layer) {
    if (layer >= FIELDS) return PLAIN;
    float hill = WIDTH_OF_HILLS[layer];
    float shape = 0.66 * along_track(meters, hill, 10 + layer) + 0.25 * along_track(meters, hill / 2.5, 20 + layer)
        + 0.09 * along_track(meters, hill / 6.0, 30 + layer);
    if (layer == MOUNTAINS) shape = 0.62 * shape + 0.26 * ridged(meters, 1650.0, 40) + 0.09 * ridged(meters, 600.0, 41) + 0.03 * ridged(meters, 220.0, 42);
    return GROUND[layer] + RELIEF[layer] * shape * (layer == MOUNTAINS ? 1.0 : smoothstep(0.0, 0.75, shape));
}

float distance_on_plain(float screen_height) { return -PLAIN * FOCAL_LENGTH / max(HORIZON - screen_height, 0.001); }

float height_on_screen(float meters_up, int layer) { return HORIZON + meters_up * screen_per_meter(layer); }

float always_covered_below(int layer) {
    const float PLAIN_FADES_IN = 0.05, SLACK = 0.004;
    return layer < VALLEY ? height_on_screen(GROUND[layer + 1], layer + 1) - SLACK
        : layer == VALLEY ? height_on_screen(PLAIN, VALLEY) - PLAIN_FADES_IN - SLACK : -1.1;
}

vec3 ink() { return mix(vec3(0.0085, 0.0110, 0.0160), vec3(0.385, 0.428, 0.460), iLight); }

float disk_across() { return 0.40 * aspect(); }

float light_below_the_disk(float across) {
    float d = (across - disk_across()) / 1.1;
    return exp(-d * d);
}

vec3 mist_color(float across) {
    vec3 night = vec3(0.116, 0.143, 0.183) * (1.0 + 0.75 * light_below_the_disk(across));
    vec3 day = vec3(0.922, 0.928, 0.924) + vec3(0.040, 0.028, 0.006) * light_below_the_disk(across);
    return mix(night, day, iLight);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return (fract((p.x + p.y) * p.z) - 0.5) * 1.5 / 255.0;
}

float smooth_noise(vec2 p, int columns) {
    vec2 left = floor(p), f = p - left;
    ivec2 left_low = ivec2(around_once(int(left.x), columns), int(left.y) + 500);
    return between_corners(hash_of_corners(left_low, columns, ENDLESS), f);
}

float noise_in_the_air(float cells_on_screen, float bend, float height, int layer, float across) {
    float k = screen_per_meter(layer), meters = train() + across / k;
    int cells = max(int(round(TRACK_METERS * k * cells_on_screen)), 1);
    float wind = 3.0 * sin(TAU * iTime / LOOP_SECONDS);
    return smooth_noise(vec2(meters / TRACK_METERS * float(cells) + wind + bend, height), cells);
}

float wisps(int layer, float across) {
    float row = float(layer) * 13.0 + 0.5 + 0.6 * sin(3.0 * TAU * iTime / LOOP_SECONDS + float(layer));
    return 0.65 * noise_in_the_air(1.7, 0.0, row, layer, across) + 0.35 * noise_in_the_air(4.6, 0.0, row + 5.0, layer, across);
}
