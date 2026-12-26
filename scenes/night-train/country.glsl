const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const float TRACK_METERS = 13200.0, TRAIN_SPEED = TRACK_METERS / LOOP_SECONDS;
const float HORIZON = -0.34, FOCAL_LENGTH = 4.2;

const int LAYERS = 9;
const int MOUNTAINS = 0, FAR_HILLS = 1, HILLS = 2, SLOPES = 3, VALLEY = 4, FIELDS = 5, MEADOWS = 6, HEDGES = 7, TRACKSIDE = 8;
const float DISTANCE[LAYERS] = float[](14000.0, 6500.0, 3000.0, 1500.0, 800.0, 400.0, 180.0, 80.0, 34.0);
const float GROUND[LAYERS] = float[](420.0, 60.0, 22.0, 0.0, -9.0, -9.5, -9.5, -9.5, -9.5);
const float RELIEF[LAYERS] = float[](1500.0, 430.0, 160.0, 62.0, 22.0, 0.0, 0.0, 0.0, 0.0);
const float WIDTH_OF_HILLS[LAYERS] = float[](4400.0, 2640.0, 1320.0, 880.0, 440.0, 220.0, 110.0, 44.0, 22.0);
const float BLUR[LAYERS] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 1.2, 2.2, 7.0, 13.0);

const float RIVER = 4400.0, RIVER_HALF_WIDTH = 96.0, PLAIN = -9.5;
const float LAKE = 10300.0, LAKE_HALF_WIDTH = 260.0;

const int VILLAGES = 11;
const vec4 VILLAGE[VILLAGES] = vec4[](
    vec4(650.0, 230.0, VALLEY, 1.0), vec4(2450.0, 150.0, FIELDS, 0.8), vec4(1500.0, 420.0, SLOPES, 0.7),
    vec4(4480.0, 330.0, VALLEY, 1.2), vec4(5300.0, 500.0, SLOPES, 0.6), vec4(7500.0, 260.0, VALLEY, 1.0),
    vec4(8200.0, 600.0, SLOPES, 0.8), vec4(9150.0, 130.0, FIELDS, 0.8), vec4(10350.0, 380.0, VALLEY, 1.1),
    vec4(12250.0, 110.0, FIELDS, 0.7), vec4(12700.0, 450.0, SLOPES, 0.6));
const int CHURCHES = 3;
const float CHURCH[CHURCHES] = float[](720.0, 7430.0, 10480.0);
const int FORESTS = 2;
const vec2 FOREST[FORESTS] = vec2[](vec2(6050.0, 420.0), vec2(11450.0, 300.0));
const int LONELY_LAMPS = 3;
const float LONELY_LAMP[LONELY_LAMPS] = float[](1800.0, 3450.0, 8650.0);

float aspect() { return iResolution.x / iResolution.y; }

float train() { return TRAIN_SPEED * iTime; }

float screen_per_meter(int layer) { return FOCAL_LENGTH / DISTANCE[layer]; }

float motion_blur(int layer) { return 0.6 * TRAIN_SPEED * iTimeDelta * screen_per_meter(layer); }

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

int around(int cell, int cells) { return (cell + 2 * cells) % cells; }

float along_track(float meters, float cell_meters, int row) {
    int cells = int(round(TRACK_METERS / cell_meters));
    float place = meters / TRACK_METERS * float(cells), left = floor(place), f = place - left;
    int cell = around(int(left), cells);
    return mix(hash(ivec2(cell, row)), hash(ivec2(cell + 1 == cells ? 0 : cell + 1, row)), f * f * (3.0 - 2.0 * f));
}

float ridged(float meters, float cell_meters, int row) { return 1.0 - abs(2.0 * along_track(meters, cell_meters, row) - 1.0); }

float way_to(float meters, float place) {
    float d = meters - place;
    return abs(d - TRACK_METERS * round(d / TRACK_METERS));
}

float near_to(float meters, float place, float reach) { return 1.0 - smoothstep(0.55 * reach, reach, way_to(meters, place)); }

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

float water_at(float meters, float bank) {
    float river = 1.0 - smoothstep(RIVER_HALF_WIDTH, RIVER_HALF_WIDTH + bank, way_to(meters, RIVER));
    float lake = 1.0 - smoothstep(LAKE_HALF_WIDTH, LAKE_HALF_WIDTH + 2.0 * bank, way_to(meters, LAKE));
    return max(river, lake);
}

float ground(float meters, int layer) {
    float hill = WIDTH_OF_HILLS[layer];
    float shape = 0.62 * along_track(meters, hill, 10 + layer) + 0.27 * along_track(meters, hill / 2.5, 20 + layer)
        + 0.11 * along_track(meters, hill / 6.0, 30 + layer);
    if (layer == MOUNTAINS) shape = 0.62 * shape + 0.26 * ridged(meters, 1650.0, 40) + 0.09 * ridged(meters, 600.0, 41) + 0.03 * ridged(meters, 220.0, 42);
    float height = GROUND[layer] + RELIEF[layer] * shape * (layer == MOUNTAINS ? 1.0 : smoothstep(0.0, 0.75, shape));
    return height;
}

float distance_on_plain(float screen_height) { return -PLAIN * FOCAL_LENGTH / max(HORIZON - screen_height, 0.001); }

float height_on_screen(float meters_up, int layer) { return HORIZON + meters_up * screen_per_meter(layer); }

vec3 ink() { return mix(vec3(0.0075, 0.0100, 0.0150), vec3(0.500, 0.555, 0.600), iLight); }

float disk_across() { return 0.40 * aspect(); }

float light_below_the_disk(float across) {
    float d = (across - disk_across()) / 1.1;
    return exp(-d * d);
}

vec3 mist_color(float across) {
    vec3 night = vec3(0.097, 0.121, 0.159) * (1.0 + 0.75 * light_below_the_disk(across));
    vec3 day = vec3(0.920, 0.925, 0.920) + vec3(0.040, 0.030, 0.008) * light_below_the_disk(across);
    return mix(night, day, iLight);
}

float haze(int layer) {
    float reach = mix(5200.0, 1500.0, iLight) / param_mist;
    return 1.0 - 0.96 * exp(-DISTANCE[layer] / reach);
}

vec3 layer_color(int layer, float across) { return mix(ink(), mist_color(across) * mix(0.86, 0.965, iLight), haze(layer)); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return (fract((p.x + p.y) * p.z) - 0.5) * 1.5 / 255.0;
}
