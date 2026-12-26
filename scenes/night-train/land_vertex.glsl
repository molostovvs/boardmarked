#include "kinds.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) out vec2 world;
layout(location = 2) flat out ivec4 what;
layout(location = 3) flat out vec4 trait;
layout(location = 4) out float wisps_here;
layout(location = 5) flat out Air air;
layout(location = 9) flat out float pixel_meters;
layout(location = 10) out vec3 mist_here;
layout(location = 11) flat out vec4 windows[WINDOWS];


const float TREE_CELL[LAYERS] = float[](0.0, 0.0, 10.0, 6.0, 5.5, 6.0, 5.0, 4.4, 5.0, 6.0, 2.2);
const int TREE_ROWS[LAYERS] = int[](1, 1, 1, 2, 3, 2, 3, 3, 2, 1, 1);
const float LEAST_WOODS[LAYERS] = float[](0.0, 0.0, 0.30, 0.34, 0.34, 0.44, 0.44, 0.50, 0.58, 0.66, 0.50);
const vec4 LEFT_RIGHT_TOP_NARROWING[18] = vec4[](
    vec4(-0.31, 0.29, 0.86, 1.00), vec4(-0.38, 0.34, 0.77, 1.00), vec4(-0.23, 0.31, 0.87, 1.00), vec4(-0.38, 0.28, 0.84, 1.00),
    vec4(-0.30, 0.20, 0.86, 1.00), vec4(-0.39, 0.37, 0.85, 0.90), vec4(-0.14, 0.11, 0.88, 1.00), vec4(-0.09, 0.12, 0.87, 1.00),
    vec4(-0.22, 0.24, 0.96, 0.10), vec4(-0.19, 0.18, 0.96, 0.10), vec4(-0.27, 0.27, 0.96, 0.10), vec4(-0.21, 0.19, 0.87, 1.00),
    vec4(-0.33, 0.31, 0.45, 0.95), vec4(-0.45, 0.48, 0.34, 0.40), vec4(-0.45, 0.32, 0.56, 0.70), vec4(-0.35, 0.40, 0.79, 0.90),
    vec4(-0.32, 0.27, 0.91, 1.00), vec4(-0.27, 0.35, 0.86, 1.00));
const int FULL[5] = int[](0, 1, 2, 15, 16), SPARSE[5] = int[](3, 4, 5, 11, 17);

void nothing() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }

vec2 corner() { return vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0; }

void quad(float across, vec2 low, vec2 high, int layer) {
    float k = screen_per_meter(layer);
    low.y = max(low.y, (always_covered_below(layer) - HORIZON) / k);
    if (low.y >= high.y) return;
    place = mix(low, high, 0.5 + 0.5 * corner());
    vec2 p = vec2(across + place.x * k, HORIZON + place.y * k);
    if (across + high.x * k < -aspect() || across + low.x * k > aspect()) nothing();
    else gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}

struct Slot { float meters; float center; ivec2 seed; };

Slot slot_at(int i, float cell_meters, int layer, int row) {
    int cells = int(round(TRACK_METERS / cell_meters));
    float cell_size = TRACK_METERS / float(cells);
    float left = train() - aspect() / screen_per_meter(layer) - 12.0;
    int cell = int(floor(left / cell_size)) + i;
    ivec2 seed = ivec2(around(cell, cells), row + 100 * layer);
    float meters = (float(cell) + 0.05 + 0.9 * hash(seed)) * cell_size;
    return Slot(meters, (meters - train()) * screen_per_meter(layer), seed);
}

float side_of_column(int column) { return float(column) / float(COLUMNS) * 2.0 - 1.0; }

float covered_below_at(int column, int layer) {
    if (layer >= VALLEY) return always_covered_below(layer);
    float side = side_of_column(column), meters = train() + side * aspect() / screen_per_meter(layer + 1);
    return height_on_screen(ground(meters, layer + 1), layer + 1) - 6.0 / iResolution.y;
}

float covered_below_between(int first_column, int last_column, int layer) {
    float lowest = covered_below_at(first_column, layer);
    if (layer < VALLEY) for (int column = first_column + 1; column <= last_column; column++) lowest = min(lowest, covered_below_at(column, layer));
    return lowest;
}

void terrain(int column, int layer) {
    if (layer > VALLEY) return;
    int edge = column + (gl_VertexIndex & 1);
    float side = side_of_column(edge);
    float x = side * aspect(), meters = train() + x / screen_per_meter(layer);
    float height = ground(meters, layer), top = TALLEST_TREE_OF_A_RIDGE + 4.0 / iResolution.y / screen_per_meter(layer);
    float bottom = (covered_below_at(edge, layer) - HORIZON) / screen_per_meter(layer) - height;
    place = vec2(0.0, (gl_VertexIndex >> 1) == 0 ? min(bottom, top) : top);
    world = vec2(meters, height);
    gl_Position = vec4(side, height_on_screen(height + place.y, layer), 0.0, 1.0);
}

float water_near(float meters, float away) {
    float river = 1.0 - smoothstep(RIVER_HALF_WIDTH, RIVER_HALF_WIDTH + 22.0, abs(from_place(meters, RIVER)));
    float lake = away < LAKE_LENGTH + 20.0 ? 1.0 - smoothstep(LAKE_HALF_WIDTH, LAKE_HALF_WIDTH + 40.0, abs(from_place(meters, LAKE))) : 0.0;
    return max(river, lake);
}

float woods(float meters, int layer) {
    float size = layer <= SLOPES ? 440.0 : layer == VALLEY ? 330.0 : 165.0;
    float noise = 0.68 * along_track(meters, size, 50 + layer) + 0.32 * along_track(meters, size / 5.0, 70 + layer);
    float dense = smoothstep(LEAST_WOODS[layer], LEAST_WOODS[layer] + 0.14, noise);
    if (layer >= WOODS) {
        dense *= 1.0 - 0.95 * min(1.6 * village_at(meters, FIELDS), 1.0);
        dense = mix(dense, layer == WOODS ? 0.0 : layer == MEADOWS ? 0.9 : 0.6, forest_at(meters));
    }
    if (layer == FIELDS) dense *= (1.0 - forest_at(meters)) * (1.0 - 0.8 * min(1.5 * village_at(meters, FIELDS), 1.0));
    return dense;
}

int sprite_for(ivec2 seed, float meters, bool bush) {
    float kind = hash(seed + 21), firs = smoothstep(0.42, 0.66, along_track(meters, 330.0, 90));
    if (bush) return 12 + int(3.0 * kind);
    if (hash(ivec2(around(int(floor(meters / 88.0)), 150), 95)) < 0.10) return 6 + int(2.0 * kind);
    if (hash(seed + 22) < 0.85 * firs) return 8 + int(3.0 * kind);
    return hash(seed + 23) < 0.66 ? FULL[int(5.0 * kind)] : SPARSE[int(5.0 * kind)];
}

float pixels_of_a_smeared_tree(int layer) { return min(meters_of_motion_blur(), 12.0) / pixel_meters; }

void draw_sprite(int sprite, float across, float foot, float per_meter, int layer) {
    const float TEXELS = 384.0;
    vec4 size = LEFT_RIGHT_TOP_NARROWING[sprite];
    float k = screen_per_meter(layer), blurred = 3.0 * exp2(trait.y) / TEXELS, smeared = min(0.5 * meters_of_motion_blur(), 6.0) * abs(per_meter);
    float lowest = max(0.0, SPRITE_GROUND + ((always_covered_below(layer) - HORIZON) / k - foot) * abs(per_meter)), highest = min(size.z + blurred, 1.0);
    if (lowest >= highest) return;
    float up = corner().y < 0.0 ? lowest : highest, narrowing = mix(1.0, size.w, min(up / size.z, 1.0));
    float aside = corner().x < 0.0 ? max(size.x * narrowing - blurred, -0.5) - smeared : min(size.y * narrowing + blurred, 0.5) + smeared;
    world = vec2(0.5 + aside, up);
    place = vec2(aside / per_meter, foot + (up - SPRITE_GROUND) / abs(per_meter));
    gl_Position = vec4((across + place.x * k) / aspect(), HORIZON + place.y * k, 0.0, 1.0);
}

void tree(int i, int layer, bool behind_houses) {
    if (TREE_CELL[layer] == 0.0) return;
    int rows = behind_houses ? 2 : TREE_ROWS[layer], in_a_row = (behind_houses ? BACK_TREES : TREES) / rows, row = i / in_a_row;
    Slot s = slot_at(i % in_a_row, TREE_CELL[layer], layer, behind_houses ? 8 + row : 1 + row);
    if (s.center > aspect() + 1.0 || (layer >= FIELDS && layer != EMBANKMENT && water_near(s.meters, DISTANCE[layer]) > 0.1)) return;
    float dense = behind_houses ? min(1.3 * village_at(s.meters, FIELDS), 0.8) : woods(s.meters, layer);
    float chance = hash(s.seed + 1);
    float copse = smoothstep(0.66, 0.90, along_track(s.meters, layer >= WOODS ? 33.0 : 66.0, 100 + layer));
    if (chance > max(0.94 * dense, behind_houses ? 0.0 : 0.62 * copse)) return;
    bool bush = layer == EMBANKMENT || hash(s.seed + 2) > 0.35 + 0.55 * dense || (layer >= WOODS && row == rows - 1 && hash(s.seed + 6) < 0.6);
    int sprite = sprite_for(s.seed, s.meters, bush);
    bool fir = sprite >= 8 && sprite <= 10, poplar = sprite == 6 || sprite == 7;
    float tall = bush ? mix(4.0, 8.0, hash(s.seed + 3)) : mix(9.0, 18.0, hash(s.seed + 3)) * (0.72 + 0.34 * dense);
    if (fir) tall *= 1.18;
    if (poplar) tall = mix(17.0, 21.0, hash(s.seed + 3));
    if (layer == NEAR_TREES) tall *= 0.75;
    if (layer == EMBANKMENT) tall = mix(1.3, 3.0, hash(s.seed + 3));
    float down = layer < FIELDS ? (float(row) + 0.7 * hash(s.seed + 5)) * (layer == VALLEY ? 6.0 : 13.0) : 0.0;
    float foot = max(ground(s.meters, layer) - down, PLAIN) - 0.3;
    if (layer >= WOODS) foot -= (float(row) - 0.5 * float(rows) + hash(s.seed + 5)) * 0.55;
    if (layer == EMBANKMENT) foot = EMBANKMENT_TOP - 0.5;
    float mirrored = hash(s.seed + 7) < 0.5 ? -1.0 : 1.0;
    float per_meter = SPRITE_HEIGHT / tall, smear = pixels_of_a_smeared_tree(layer);
    float softer = layer == EMBANKMENT ? 3.0 : layer == NEAR_TREES ? 1.3 : layer == HEDGES ? 0.7 : 0.0;
    int samples = clamp(int(smear / max(2.2, 0.75 * exp2(softer))), 1, 5);
    float detail = log2(max(384.0 * per_meter * pixel_meters, 0.5)) + max(softer, log2(max(smear / float(samples), 1.0)));
    trait = vec4(mirrored * per_meter, detail, float(samples), sprite >= 12 && sprite <= 14 ? 0.13 : 0.05);
    what.zw = ivec2(sprite % 6, sprite / 6);
    draw_sprite(sprite, s.center, foot, mirrored * per_meter, layer);
}

Window window_of_house(int i, float half_width, float high, float kind) {
    ivec2 seed = ivec2(int(kind * 8192.0), 3);
    bool attic = i == WINDOWS - 1, gable_end = is_gable_end(kind);
    float eaves = height_of_eaves(high, gable_end);
    if (hash(seed + ivec2(0, i)) > (attic ? (gable_end ? 0.45 : 0.0) : 0.60)) return Window(vec2(0.0), 0.0, 0.0);
    vec2 middle = attic ? vec2(0.0, eaves + 0.9) : vec2((float(i) - 1.0) * 0.58 * half_width + mix(-0.4, 0.4, hash(seed + ivec2(1, i))), 0.44 * eaves);
    return Window(middle, attic ? 0.42 : mix(0.45, 0.80, hash(seed + ivec2(3, i))), mix(0.35, 1.0, hash(seed + ivec2(2, i))));
}

void house(int i, int layer) {
    if (layer != FIELDS) return;
    int in_a_row = HOUSES / 2, row = i / in_a_row;
    Slot s = slot_at(i % in_a_row, row == 0 ? 16.0 : 24.0, layer, 20 + row);
    if (hash(s.seed + 1) > village_at(s.meters, layer) * (row == 0 ? 0.95 : 0.75) || water_near(s.meters, DISTANCE[layer]) > 0.05) return;
    for (int c = 0; c < CHURCHES; c++)
        if (abs(from_place(s.meters, CHURCH[c])) < 21.0) return;
    float half_width = mix(4.2, 8.0, hash(s.seed + 3)), high = mix(7.0, 9.8, hash(s.seed + 4)) + (row == 0 ? 1.8 : 0.0);
    float lit = hash(s.seed + 2) < 0.66 * param_villages ? 1.0 : 0.0;
    trait = vec4(half_width, high, lit, hash(s.seed + 6));
    if (lit > 0.0) for (int w = 0; w < WINDOWS; w++) windows[w] = packed(window_of_house(w, half_width, high, trait.w));
    world = vec2(PLAIN - (row == 0 ? 0.0 : 0.9), 0.0);
    quad(s.center, vec2(-half_width - ROOM_FOR_GLOW, PLAIN - ROOM_FOR_GLOW), vec2(half_width + ROOM_FOR_GLOW, PLAIN + high + ROOM_FOR_GLOW), layer);
}

void lamp(int i, int layer, bool mirrored) {
    Slot s = slot_at(i, 27.5, layer, 30);
    if (hash(s.seed + 1) > 0.85 * min(1.5 * village_at(s.meters, layer), 1.0) * min(param_villages, 1.0)) return;
    trait = vec4(hash(s.seed + 2), 0.0, 0.0, 0.0);
    if (mirrored) {
        if (water_near(s.meters, LAKE_LENGTH) < 0.5 && abs(from_place(s.meters, RIVER)) > 90.0) return;
        quad(s.center, vec2(-5.0, PLAIN - 34.0), vec2(5.0, PLAIN - 0.6), layer);
    } else if (water_near(s.meters, DISTANCE[layer]) < 0.05) quad(s.center, vec2(-13.0, PLAIN - 5.0), vec2(13.0, PLAIN + LAMP_POST + 12.0), layer);
}

void far_light(int i, int layer) {
    Slot s = slot_at(i, 12.0, layer, 40);
    if (hash(s.seed + 1) > 0.42 * village_at(s.meters, layer) * param_villages + 0.004) return;
    float foot = ground(s.meters, layer) - (layer == SLOPES ? 34.0 : 15.0) * hash(s.seed + 2);
    float up = max(foot, PLAIN + 1.0) + 3.0, reach = layer == SLOPES ? 26.0 : 15.0;
    trait = vec4(reach, up, mix(0.35, 1.0, hash(s.seed + 3)), 0.0);
    quad(s.center, vec2(-reach, up - reach), vec2(reach, up + reach), layer);
}

void church(int i, int layer) {
    if (layer != FIELDS) return;
    quad(-from_place(train(), CHURCH[i]) * screen_per_meter(layer), vec2(-20.0, PLAIN - 6.0), vec2(30.0, PLAIN + 42.0), layer);
}

void glow(int i, int layer) {
    if (int(VILLAGE[i].z) != layer) return;
    float reach = 1.05 * VILLAGE[i].y, high = layer == FIELDS ? 34.0 : layer == VALLEY ? 50.0 : 80.0;
    trait = vec4(reach, high, VILLAGE[i].w, 0.0);
    quad(-from_place(train(), VILLAGE[i].x) * screen_per_meter(layer), vec2(-reach, PLAIN - 0.5 * high), vec2(reach, PLAIN + high), layer);
}

void band(int column, float low, float high, int layer) {
    vec2 side = vec2(float(column + (gl_VertexIndex & 1)) / float(BANDS) * 2.0 - 1.0, corner().y);
    const int COLUMNS_OF_A_BAND = COLUMNS / BANDS;
    float covered = covered_below_between(column * COLUMNS_OF_A_BAND, (column + 1) * COLUMNS_OF_A_BAND, layer);
    low = clamp((covered - HORIZON) / screen_per_meter(layer), low, high);
    world = vec2(train() + side.x * aspect() / screen_per_meter(layer), side.y < 0.0 ? low : high);
    place = side;
    gl_Position = vec4(side.x, height_on_screen(world.y, layer), 0.0, 1.0);
}

float height_of_wires(float from_pole) {
    float u = from_pole / METERS_BETWEEN_POLES;
    return PLAIN + POLE_HEIGHT - 6.0 * u * (1.0 - u);
}

void wires(int i, int layer) {
    float k = screen_per_meter(layer), blur = 1.3 * pixel_meters + 0.5 * meters_of_motion_blur();
    float half_pole = 0.75 + 2.0 * blur, margin = 2.0 * pixel_meters + 0.03;
    int span = int(floor((train() - aspect() / k) / METERS_BETWEEN_POLES)) + i / PIECES_OF_A_SPAN, piece = i % PIECES_OF_A_SPAN;
    float strung = line_between_poles(span), x, y;
    if (piece == 0) {
        if (max(strung, line_between_poles(span - 1)) == 0.0) return;
        x = corner().x * half_pole;
        y = corner().y < 0.0 ? PLAIN - 1.0 : PLAIN + POLE_HEIGHT + 1.0;
    } else {
        if (strung == 0.0) return;
        x = mix(half_pole, METERS_BETWEEN_POLES - half_pole, float(piece - 1 + (gl_VertexIndex & 1)) / float(PIECES_OF_A_SPAN - 1));
        y = height_of_wires(x) + (corner().y < 0.0 ? -0.85 - margin : -0.15 + margin);
    }
    world = vec2(float(span) * METERS_BETWEEN_POLES + x, y);
    gl_Position = vec4((world.x - train()) * k / aspect(), height_on_screen(y, layer), 0.0, 1.0);
}

void plain(int column) {
    float side = side_of_column(column + (gl_VertexIndex & 1));
    float y = (gl_VertexIndex >> 1) == 0 ? -1.0 : height_on_screen(PLAIN, VALLEY);
    place = vec2(side * aspect(), y);
    gl_Position = vec4(side, y, 0.0, 1.0);
}

void draw_instance(int instance) {
    nothing();
    place = world = vec2(0.0);
    trait = vec4(0.0);
    for (int w = 0; w < WINDOWS; w++) windows[w] = vec4(0.0);
    int layer = instance / SLOTS, i = instance % SLOTS;
    what = ivec4(TERRAIN, layer, 0, 0);
    pixel_meters = 2.0 / iResolution.y / screen_per_meter(layer);
    air = Air(DISTANCE[layer] / mix(9000.0, 6200.0, iLight), FOG_DEPTH[layer] * mix(1.0, 1.25, iLight), GROUND[layer], 1.0 / FOG_HEIGHT[layer]);
    if (i < FIRST_GLOW) {
        if (layer < FIELDS) terrain(i, layer);
        else if (layer == FIELDS) {
            what.x = GROUND_PLANE;
            plain(i);
        }
    } else if (i < FIRST_REFLECTION) {
        what.x = GLOW;
        glow(i - FIRST_GLOW, layer);
    } else if (i < FIRST_BACK_TREE) {
        what.x = REFLECTION;
        if (layer == FIELDS) lamp(i - FIRST_REFLECTION, layer, true);
    } else if (i < FIRST_CHURCH) {
        what.x = TREE;
        if (layer == FIELDS) tree(i - FIRST_BACK_TREE, layer, true);
    } else if (i < FIRST_HOUSE) {
        what.x = CHURCH_HOUSE;
        church(i - FIRST_CHURCH, layer);
    } else if (i < FIRST_LIGHT) {
        what.x = HOUSE;
        house(i - FIRST_HOUSE, layer);
    } else if (i < FIRST_TREE) {
        int n = i - FIRST_LIGHT;
        what.x = layer == FIELDS ? LAMP : LIGHT;
        if (layer == FIELDS && n < REFLECTIONS) lamp(n, layer, false);
        else if (layer == SLOPES || layer == VALLEY) far_light(n, layer);
    } else if (i < FIRST_WIRES) {
        what.x = TREE;
        tree(i - FIRST_TREE, layer, false);
    } else if (i < FIRST_MIST) {
        what.x = WIRES;
        if (layer == NEAR_TREES) wires(i - FIRST_WIRES, layer);
    } else if (i < FIRST_BANK) {
        what.x = MIST;
        float reach = 0.5 * RELIEF[layer] + 2.6 * FOG_HEIGHT[layer];
        float low = GROUND[layer] - FOG_HEIGHT[layer], high = GROUND[layer] + reach;
        if (layer < NEAR_TREES) band(i - FIRST_MIST, low, high, layer);
        place.y = (world.y - low) / (high - low);
    } else {
        what.x = BANK;
        if (layer == EMBANKMENT) band(i - FIRST_BANK, EMBANKMENT_TOP - 1.2, EMBANKMENT_TOP + 1.0, layer);
    }
    mist_here = mist_color(gl_Position.x * aspect());
    if (gl_Position.xy == vec2(0.0)) wisps_here = 0.0;
    else if (what.x == WIRES) wisps_here = mix(wisps(layer, -aspect()), wisps(layer, aspect()), 0.5 + 0.5 * gl_Position.x);
    else wisps_here = wisps(layer, gl_Position.x * aspect());
}
