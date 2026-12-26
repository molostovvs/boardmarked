layout(location = 0) out vec2 place;
layout(location = 1) out vec2 world;
layout(location = 2) flat out ivec2 what;
layout(location = 3) flat out vec4 trait;
layout(location = 4) out float wisps_here;

#include "kinds.glsl"

const float TREE_CELL[LAYERS] = float[](0.0, 0.0, 10.0, 6.0, 5.5, 6.0, 5.0, 4.4, 5.0, 6.0, 2.2);
const int TREE_ROWS[LAYERS] = int[](1, 1, 1, 2, 3, 2, 3, 3, 2, 1, 1);
const float LEAST_WOODS[LAYERS] = float[](0.0, 0.0, 0.30, 0.34, 0.34, 0.44, 0.44, 0.50, 0.58, 0.66, 0.50);
const int FULL[5] = int[](0, 1, 2, 15, 16), SPARSE[5] = int[](3, 4, 5, 11, 17);

void nothing() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }

vec2 corner() { return vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0; }

void quad(float across, vec2 low, vec2 high, int layer) {
    float k = screen_per_meter(layer);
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

void terrain(int column, int layer) {
    if (layer > VALLEY) return;
    float side = float(column + (gl_VertexIndex & 1)) / float(COLUMNS) * 2.0 - 1.0;
    float x = side * aspect(), meters = train() + x / screen_per_meter(layer);
    float height = ground(meters, layer), top = TALLEST_TREE_OF_A_RIDGE + 4.0 / iResolution.y / screen_per_meter(layer);
    float bottom = -0.17 / screen_per_meter(layer) - height;
    place = vec2(0.0, (gl_VertexIndex >> 1) == 0 ? min(bottom, -1.0) : top);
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

void tree(int i, int layer, bool behind_houses) {
    if (TREE_CELL[layer] == 0.0) return;
    int rows = behind_houses ? 2 : TREE_ROWS[layer], in_a_row = (behind_houses ? BACK_TREES : TREES) / rows, row = i / in_a_row;
    Slot s = slot_at(i % in_a_row, TREE_CELL[layer], layer, behind_houses ? 8 + row : 1 + row);
    if (s.center > aspect() + 1.0 || (layer >= FIELDS && layer != EMBANKMENT && water_near(s.meters, DISTANCE[layer]) > 0.1)) return;
    float dense = behind_houses ? min(1.3 * village_at(s.meters, FIELDS), 0.8) : woods(s.meters, layer);
    float chance = hash(s.seed + 1);
    float copse = smoothstep(0.66, 0.90, along_track(s.meters, layer >= WOODS ? 33.0 : 66.0, 100 + layer));
    if (chance > max(0.94 * dense, behind_houses ? 0.0 : 0.62 * copse)) return;
    bool bush = hash(s.seed + 2) > 0.35 + 0.55 * dense || (layer >= WOODS && row == rows - 1 && hash(s.seed + 6) < 0.6);
    int sprite = sprite_for(s.seed, s.meters, bush);
    bool fir = sprite >= 8 && sprite <= 10, poplar = sprite == 6 || sprite == 7;
    float tall = bush ? mix(4.0, 8.0, hash(s.seed + 3)) : mix(9.0, 18.0, hash(s.seed + 3)) * (0.72 + 0.34 * dense);
    if (fir) tall *= 1.18;
    if (poplar) tall = mix(17.0, 21.0, hash(s.seed + 3));
    if (layer == NEAR_TREES) tall *= 0.75;
    if (layer == EMBANKMENT) {
        sprite = 12 + int(3.0 * hash(s.seed + 21));
        tall = mix(1.3, 3.0, hash(s.seed + 3));
    }
    float down = layer < FIELDS ? (float(row) + 0.7 * hash(s.seed + 5)) * (layer == VALLEY ? 6.0 : 13.0) : 0.0;
    float foot = max(ground(s.meters, layer) - down, PLAIN) - 0.3;
    if (layer >= WOODS) foot -= (float(row) - 0.5 * float(rows) + hash(s.seed + 5)) * 0.55;
    if (layer == EMBANKMENT) foot = EMBANKMENT_TOP - 0.5;
    float half_width = 0.5 * tall / SPRITE_HEIGHT, mirrored = hash(s.seed + 7) < 0.5 ? -1.0 : 1.0;
    float room = min(0.5 * meters_of_motion_blur(), 6.0);
    trait = vec4(tall, foot, float(sprite), mirrored);
    half_width *= fir ? 0.62 : poplar ? 0.40 : bush ? 1.0 : 0.88;
    quad(s.center, vec2(-half_width - room, foot - SPRITE_GROUND * tall / SPRITE_HEIGHT), vec2(half_width + room, foot + tall * 1.03), layer);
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

void band(float low, float high, int layer) {
    world = vec2(train() + corner().x * aspect() / screen_per_meter(layer), mix(low, high, 0.5 + 0.5 * corner().y));
    place = corner();
    gl_Position = vec4(corner().x, height_on_screen(world.y, layer), 0.0, 1.0);
}

void plain() {
    float y = (gl_VertexIndex >> 1) == 0 ? -1.0 : height_on_screen(PLAIN, VALLEY);
    place = vec2(corner().x * aspect(), y);
    gl_Position = vec4(corner().x, y, 0.0, 1.0);
}

void main() {
    nothing();
    place = world = vec2(0.0);
    trait = vec4(0.0);
    int layer = gl_InstanceIndex / SLOTS, i = gl_InstanceIndex % SLOTS;
    what = ivec2(TERRAIN, layer);
    if (i < FIRST_GLOW) {
        if (layer < FIELDS) terrain(i, layer);
        else if (layer == FIELDS && i == 0) {
            what.x = GROUND_PLANE;
            plain();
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
        if (layer == NEAR_TREES) band(PLAIN - 1.0, PLAIN + POLE_HEIGHT + 1.0, layer);
    } else if (i < FIRST_BANK) {
        what.x = MIST;
        float reach = 0.5 * RELIEF[layer] + 2.6 * FOG_HEIGHT[layer];
        if (layer < NEAR_TREES) band(GROUND[layer] - 1.0 * FOG_HEIGHT[layer], GROUND[layer] + reach, layer);
    } else {
        what.x = BANK;
        if (layer == EMBANKMENT) band(EMBANKMENT_TOP - 1.2, EMBANKMENT_TOP + 1.0, layer);
    }
    wisps_here = gl_Position.xy == vec2(0.0) ? 0.0 : wisps(layer, gl_Position.x * aspect());
}
