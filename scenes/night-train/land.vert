layout(location = 0) out vec2 place;
layout(location = 1) out vec2 world;
layout(location = 2) flat out ivec2 what;
layout(location = 3) flat out vec4 size;
layout(location = 4) flat out vec4 trait;

#include "kinds.glsl"

void nothing() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }

void quad(vec2 center, vec2 half_size, int layer) {
    float stretched = half_size.x + 0.5 * motion_blur(layer);
    vec2 margin = vec2(stretched, half_size.y) + 2.0 * BLUR[layer] * 2.0 / iResolution.y;
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    place = corner * margin / screen_per_meter(layer);
    size.zw = half_size / screen_per_meter(layer);
    vec2 p = center + corner * margin;
    if (abs(center.x) > aspect() + margin.x) nothing();
    else gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}

struct Slot { float meters; float center; ivec2 seed; };

Slot slot_at(int i, float cell_meters, int layer, int row) {
    int cells = int(round(TRACK_METERS / cell_meters));
    float left = train() - aspect() / screen_per_meter(layer) - 1.5 * cell_meters;
    int cell = int(floor(left / cell_meters)) + i;
    ivec2 seed = ivec2(around(cell, cells), row + 100 * layer);
    float meters = (float(cell) + 0.15 + 0.7 * hash(seed)) * cell_meters;
    return Slot(meters, (meters - train()) * screen_per_meter(layer), seed);
}

void terrain(int column, int layer) {
    if (layer > VALLEY) return;
    float side = float(column + (gl_VertexIndex & 1)) / float(COLUMNS) * 2.0 - 1.0;
    float x = side * aspect(), meters = train() + x / screen_per_meter(layer);
    float height = ground(meters, layer), top = TALLEST_TREE_OF_A_RIDGE + 4.0 * BLUR[layer] / iResolution.y / screen_per_meter(layer);
    float bottom = (-0.17) / screen_per_meter(layer) - height;
    place = vec2(0.0, (gl_VertexIndex >> 1) == 0 ? min(bottom, -1.0) : top);
    world = vec2(meters, height);
    gl_Position = vec4(side, height_on_screen(height + place.y, layer), 0.0, 1.0);
}

void tree(int i, int layer) {
    const float CELL[LAYERS] = float[](0.0, 0.0, 0.0, 0.0, 12.0, 8.0, 5.0, 4.0, 11.0);
    if (CELL[layer] == 0.0) return;
    Slot s = slot_at(i, CELL[layer], layer, 1);
    if (s.center > aspect() + 0.8 || water_at(s.meters, 20.0) > 0.05) return;
    float forest = layer >= MEADOWS ? forest_at(s.meters) : 0.0;
    float groups = smoothstep(0.58, 0.84, along_track(s.meters, layer == VALLEY ? 120.0 : 73.3333, 50 + layer));
    float wanted = max(groups * (layer >= HEDGES ? 0.30 : 0.85), forest * 0.9) + 0.02;
    if (layer == TRACKSIDE) wanted = 0.25 * forest;
    if (hash(s.seed + 1) > wanted) return;
    float pointed = step(hash(ivec2(s.seed.x * int(CELL[layer]) / 88, 7)), 0.25 + 0.5 * forest);
    bool shrub = hash(s.seed + 6) > (layer >= HEDGES ? 0.12 : 0.5) + 0.8 * forest;
    if (shrub) pointed = 0.0;
    float tall = shrub ? mix(2.0, 4.5, hash(s.seed + 2)) : mix(7.0, 14.0, hash(s.seed + 2)) * mix(1.0, 1.3, max(pointed, forest));
    float wide = shrub ? tall * mix(1.0, 1.9, hash(s.seed + 3)) : tall * mix(mix(0.36, 0.55, hash(s.seed + 3)), 0.19, pointed);
    float foot = ground(s.meters, layer) - 0.4 - (layer == VALLEY ? 9.0 : layer >= MEADOWS ? 1.3 : 0.5) * hash(s.seed + 5);
    trait = vec4(shrub ? -1.0 : pointed, hash(s.seed + 4) * 50.0, foot, 0.0);
    quad(vec2(s.center, height_on_screen(foot + 0.5 * tall, layer)), vec2(wide, 0.5 * tall) * screen_per_meter(layer), layer);
}

struct House { Slot slot; float width; float height; float foot; bool exists; bool lit; };

House house_at(int i, int layer) {
    float cell = layer == SLOPES ? 40.0 : layer == VALLEY ? 24.0 : 22.0;
    House h;
    h.slot = slot_at(i, cell, layer, 2);
    Slot s = h.slot;
    h.exists = hash(s.seed + 1) < max(village_at(s.meters, layer), 0.012) && water_at(s.meters, 30.0) < 0.02;
    h.lit = hash(s.seed + 2) < 0.62 * param_villages;
    h.width = mix(8.0, 14.0, hash(s.seed + 3));
    h.height = mix(6.5, 9.5, hash(s.seed + 4));
    float down_the_slope = layer == SLOPES ? 34.0 : layer == VALLEY ? 15.0 : 1.0;
    h.foot = max(ground(s.meters, layer) - down_the_slope * hash(s.seed + 5) - 0.5, PLAIN + 0.4);
    return h;
}

void house(int i, int layer) {
    if (layer < SLOPES || layer > FIELDS) return;
    House h = house_at(i, layer);
    if (!h.exists) return;
    trait = vec4(h.lit ? 1.0 : 0.0, hash(h.slot.seed + 6), h.foot, hash(h.slot.seed + 7));
    quad(vec2(h.slot.center, height_on_screen(h.foot + 0.5 * h.height, layer)), 0.5 * vec2(h.width, h.height) * screen_per_meter(layer), layer);
}

void light(int i, int layer, bool mirrored) {
    if (layer < SLOPES || layer > FIELDS) return;
    House h = house_at(i / 2, layer);
    bool street_lamp = (i & 1) == 1;
    float meters = h.slot.meters + (street_lamp ? 11.0 : 0.0);
    bool shines = street_lamp ? hash(h.slot.seed + 8) < 0.45 * village_at(meters, layer) : h.exists && h.lit;
    if (!shines) return;
    float height = h.foot + (street_lamp ? 6.5 : 0.38 * h.height), radius = street_lamp ? 0.062 : 0.050;
    radius *= layer == FIELDS ? 1.6 : 1.0;
    float strength = (street_lamp ? 0.85 : 0.5) * (layer == SLOPES ? 0.7 : 1.0);
    vec2 center = vec2(h.slot.center + (street_lamp ? 11.0 * screen_per_meter(layer) : 0.0), height_on_screen(height, layer));
    vec2 half_size = vec2(radius);
    if (mirrored) {
        if (water_at(meters, 200.0) == 0.0) return;
        float shore = height_on_screen(PLAIN, layer);
        center.y = 2.0 * shore - center.y - 0.15;
        half_size = vec2(0.012, 0.20);
        strength *= 0.55;
    }
    trait = vec4(street_lamp ? 1.0 : 0.0, strength, 0.0, 0.0);
    quad(center, half_size, layer);
}

float from_train(float place) {
    float d = place - train();
    return d - TRACK_METERS * round(d / TRACK_METERS);
}

void church(int i, int layer) {
    if (layer != VALLEY) return;
    float foot = ground(CHURCH[i], layer) - 5.0;
    trait.z = foot;
    quad(vec2(from_train(CHURCH[i]) * screen_per_meter(layer), height_on_screen(foot + 17.0, layer)), vec2(13.0, 17.0) * screen_per_meter(layer), layer);
}

void bridge(int layer) {
    if (layer != FIELDS) return;
    float k = screen_per_meter(layer);
    quad(vec2(from_train(RIVER) * k, height_on_screen(PLAIN, layer)), vec2(BRIDGE_HALF_LENGTH, BRIDGE_HEIGHT) * k, layer);
}

void lonely_lamp(int i, int layer) {
    if (layer != MEADOWS) return;
    float foot = ground(LONELY_LAMP[i], layer), k = screen_per_meter(layer);
    trait.z = foot;
    quad(vec2(from_train(LONELY_LAMP[i]) * k, height_on_screen(foot + LAMP_POST - 1.0, layer)), vec2(14.0, LAMP_POST + 1.0) * k, layer);
}

void wires(int layer) {
    if (layer != HEDGES) return;
    float k = screen_per_meter(layer);
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    float low = GROUND[layer] - 1.0, high = GROUND[layer] + POLE_HEIGHT + 1.0;
    world = vec2(train() + corner.x * aspect() / k, mix(low, high, 0.5 + 0.5 * corner.y));
    gl_Position = vec4(corner.x, height_on_screen(world.y, layer), 0.0, 1.0);
}

void plain(int layer) {
    if (layer != FIELDS) return;
    float y = (gl_VertexIndex >> 1) == 0 ? -1.0 : height_on_screen(PLAIN, VALLEY);
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    place = vec2(side * aspect(), y);
    gl_Position = vec4(side, y, 0.0, 1.0);
}

void mist(int layer) {
    float base = height_on_screen(GROUND[layer] + 0.25 * RELIEF[layer], layer);
    float half_height = 0.055 + 0.09 * float(layer) / float(LAYERS);
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    place = vec2(corner.x * aspect(), corner.y);
    world = vec2(train() + corner.x * aspect() / screen_per_meter(layer), 0.0);
    gl_Position = vec4(corner.x, base + corner.y * half_height, 0.0, 1.0);
}

void main() {
    nothing();
    place = world = vec2(0.0);
    size = trait = vec4(0.0);
    int layer = gl_InstanceIndex / SLOTS, i = gl_InstanceIndex % SLOTS;
    what = ivec2(GROUND_PLANE, layer);
    if (i < FIRST_REFLECTION) plain(layer);
    else if (i < FIRST_BRIDGE) {
        what.x = REFLECTION;
        if (layer == FIELDS) light(i - FIRST_REFLECTION, VALLEY, true);
    } else if (i < FIRST_COLUMN) {
        what.x = BRIDGE;
        bridge(layer);
    } else if (i < FIRST_CHURCH) {
        what.x = TERRAIN;
        terrain(i - FIRST_COLUMN, layer);
    } else if (i < FIRST_TREE) {
        what.x = CHURCH_TOWER;
        church(i - FIRST_CHURCH, layer);
    } else if (i < FIRST_HOUSE) {
        what.x = TREE;
        tree(i - FIRST_TREE, layer);
    } else if (i < FIRST_LIGHT) {
        what.x = HOUSE;
        house(i - FIRST_HOUSE, layer);
    } else if (i < FIRST_LONELY) {
        what.x = LIGHT;
        light(i - FIRST_LIGHT, layer, false);
    } else if (i < FIRST_WIRES) {
        what.x = LONELY;
        lonely_lamp(i - FIRST_LONELY, layer);
    } else if (i < FIRST_MIST) {
        what.x = WIRES;
        wires(layer);
    } else {
        what.x = MIST;
        mist(layer);
    }
}
