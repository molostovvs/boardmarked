layout(location = 0) in vec2 place;
layout(location = 1) in vec2 world;
layout(location = 2) flat in ivec2 what;
layout(location = 3) flat in vec4 size;
layout(location = 4) flat in vec4 trait;
layout(location = 0) out vec4 result;

#include "kinds.glsl"

const float LYING_MIST[LAYERS] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 0.8, 0.40, 0.10, 0.04);

float pixel_meters, across;

float smooth_noise(vec2 p, int columns) {
    vec2 left = floor(p), f = p - left;
    int x = around(int(left.x), columns), next = x + 1 == columns ? 0 : x + 1, y = int(left.y) + 500;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(ivec2(x, y)), hash(ivec2(next, y)), f.x), mix(hash(ivec2(x, y + 1)), hash(ivec2(next, y + 1)), f.x), f.y);
}

float noise_on_track(vec2 meters, float cell) { return smooth_noise(meters / cell, int(round(TRACK_METERS / cell))); }

float free_noise(vec2 p) { return smooth_noise(p + 4096.0, 1 << 20); }

float edge_softness(int layer) { return BLUR[layer] * pixel_meters; }

float below(float line, float y, float softness) { return smoothstep(-softness, softness, line - y); }

float within(float x, float half_width, float softness) {
    float smear = 0.5 * motion_blur(what.y) / screen_per_meter(what.y), soft = softness + smear;
    float inside = smoothstep(-soft, soft, half_width - abs(x));
    return inside * min(1.0, 2.0 * half_width / (half_width + soft));
}

vec3 with_ground_mist(vec3 color, float meters_down, int layer) {
    float down = max(meters_down, 0.0) * screen_per_meter(layer);
    float rising = 1.0 - exp(-down * mix(9.0, 13.0, iLight) * param_mist * LYING_MIST[layer]);
    return mix(color, mist_color(across), 0.86 * rising);
}

float treeline(float meters, int layer) {
    if (layer == MOUNTAINS) return 0.0;
    float cover = smoothstep(0.36, 0.74, along_track(meters, 440.0, 60 + layer) + 0.12 * along_track(meters, 55.0, 70 + layer) - 0.06);
    float crowns = along_track(meters, 11.0, 80 + layer) * 0.52 + along_track(meters, 4.8, 90 + layer) * 0.30;
    crowns += (layer >= SLOPES ? 0.18 : 0.09) * along_track(meters, 1.5, 110 + layer);
    return cover * (3.0 + 12.0 * crowns);
}

vec4 terrain(int layer) {
    float line = treeline(world.x, layer), down = line - place.y;
    float cover = below(line, place.y, edge_softness(layer));
    float cell = layer <= FAR_HILLS ? 440.0 : layer == HILLS ? 220.0 : 66.0;
    float patches = noise_on_track(vec2(world.x, down * 3.5), cell) - 0.5, detail = noise_on_track(vec2(world.x, down * 3.0), 0.25 * cell) - 0.5;
    float woods = smoothstep(18.0, 6.0, down) * smoothstep(1.0, 9.0, line);
    vec3 color = layer_color(layer, across);
    color *= 1.0 + (layer == MOUNTAINS ? 0.35 : 1.0) * mix(0.34, 0.060, iLight) * (patches + 0.5 * detail) - 0.20 * mix(1.0, 0.25, iLight) * woods;
    return vec4(with_ground_mist(color, down - 7.0 * woods, layer), 1.0) * cover;
}

vec3 water(vec2 p, vec2 meters, float shore) {
    float down = height_on_screen(PLAIN, VALLEY) - p.y;
    float ripples = free_noise(vec2(meters.x * 0.10 + 0.05 * iTime, meters.y * 0.045)) - 0.5;
    float broad = free_noise(vec2(meters.x * 0.012, meters.y * 0.011)) - 0.5;
    vec3 far_sky = mist_color(across) * mix(0.95, 1.02, iLight), high_sky = mix(vec3(0.030, 0.040, 0.059), vec3(0.880, 0.900, 0.910), iLight);
    vec3 color = mix(far_sky, high_sky, smoothstep(0.0, 0.50, down));
    color *= 1.0 + mix(0.26, 0.030, iLight) * (ripples * smoothstep(0.03, 0.25, down) + broad);
    float mirrored_hills = 0.55 * smoothstep(0.105, 0.0, down + 0.05 * ripples + 0.05 * broad);
    color = mix(color, layer_color(VALLEY, across), mirrored_hills);
    return color * (1.0 - mix(0.55, 0.16, iLight) * smoothstep(0.82, 1.0, shore));
}

vec4 ground_plane() {
    float away = distance_on_plain(place.y), k = FOCAL_LENGTH / away;
    vec2 meters = vec2(train() + place.x / k, away);
    float bank_noise = 26.0 * (along_track(meters.x + 0.35 * away, 44.0, 130) - 0.5) + 14.0 * (free_noise(vec2(away * 0.035, 3.0)) - 0.5);
    float shore = max(1.0 - (way_to(meters.x, RIVER) + bank_noise - RIVER_HALF_WIDTH) / 40.0, 1.0 - (way_to(meters.x, LAKE) + 2.0 * bank_noise - LAKE_HALF_WIDTH) / 40.0);
    float softness = 0.02 + 0.6 * (pixel_meters + 0.5 * TRAIN_SPEED * iTimeDelta) / 40.0;
    float wet = smoothstep(1.0 - softness, 1.0 + softness, shore);
    float moving = TRAIN_SPEED * iTimeDelta;
    float broad = noise_on_track(meters, 66.0) - 0.5, middle = noise_on_track(meters, 13.2) - 0.5, fine = noise_on_track(meters * vec2(1.0, 0.5), 2.2) - 0.5;
    float texture = broad + 0.6 * middle * smoothstep(8.0, 3.0, moving) * smoothstep(420.0, 160.0, away)
        + 0.5 * fine * smoothstep(1.2, 0.3, moving) * smoothstep(110.0, 40.0, away);
    float lying_mist = 1.0 - exp(-away * param_mist / mix(250.0, 210.0, iLight));
    vec3 grass = mix(ink() * mix(1.9, 1.24, iLight), mist_color(across), lying_mist);
    grass *= 1.0 + mix(0.80, 0.13, iLight) * texture;
    vec3 color = wet > 0.0 ? mix(grass, water(place, meters, 2.0 - shore), wet) : grass;
    color *= 1.0 - mix(0.40, 0.10, iLight) * (1.0 - wet) * smoothstep(0.80, 1.0, shore) * smoothstep(500.0, 100.0, away);
    return vec4(color, 1.0) * smoothstep(0.0, 0.045, height_on_screen(PLAIN, VALLEY) - place.y);
}

float crown(vec2 p, float seed) {
    ivec2 id = ivec2(int(seed * 997.0), 0);
    float inside = -1.0;
    for (int i = 0; i < 8; i++) {
        vec2 h = vec2(hash(id + ivec2(i, 1)), hash(id + ivec2(i, 2)));
        float up = (float(i) + h.y) / 8.0, spread = 0.56 * (1.0 - 0.75 * up * up);
        vec2 center = vec2((h.x * 2.0 - 1.0) * spread, 0.30 + 0.48 * up);
        float radius = mix(0.44, 0.27, up);
        inside = max(inside, 1.0 - length((p - center) * vec2(1.0, 1.75)) / radius);
    }
    return inside;
}

float mound(vec2 p, float seed) {
    float humps = 0.65 * free_noise(vec2(p.x * 2.3 + seed * 9.0, 1.5)) + 0.35 * free_noise(vec2(p.x * 5.7 + seed * 9.0, 4.5));
    return 1.5 * ((1.0 - p.x * p.x) * (0.42 + 0.62 * humps) - p.y);
}

vec4 tree(int layer) {
    float tall = 2.0 * size.w, wide = size.z;
    float t = (place.y + size.w) / tall, x = place.x / wide, metric = min(tall, wide);
    vec2 ragged = vec2(place.x, place.y) / (0.24 * metric) + trait.y * 9.0;
    float leaves = 0.55 * free_noise(ragged) + 0.30 * free_noise(ragged * 2.3) + 0.15 * free_noise(ragged * 5.1) - 0.5;
    float smear = 0.5 * motion_blur(layer) / screen_per_meter(layer) / wide;
    float soft = 2.2 * edge_softness(layer) / metric + smear;
    bool pointed = trait.x > 0.5, shrub = trait.x < 0.0;
    float branches = fract((1.0 - t) * 9.0 + trait.y);
    float inside = pointed ? 2.2 * ((1.0 - t) * (0.72 + 0.28 * branches) - abs(x)) + 0.5 * leaves * (1.0 - t) : shrub ? mound(vec2(x, t), trait.y) + 0.45 * leaves : crown(vec2(x, t), trait.y) + 0.95 * leaves;
    float cover = smoothstep(-soft, soft + 0.24, inside) / (1.0 + smear);
    float trunk = within(place.x, 0.018 * tall, edge_softness(layer)) * step(t, 0.42) * (tall > 5.0 ? 1.0 : 0.0);
    cover = max(cover, trunk) * smoothstep(-0.02, shrub ? 0.22 : 0.05, t) * smoothstep(1.02, 0.96, t);
    vec3 color = with_ground_mist(layer_color(layer, across) * mix(0.84, 0.985, iLight), 0.62 * tall * (1.0 - t), layer);
    return vec4(color, 1.0) * cover;
}

vec3 lamp_light() { return param_lamps; }

vec4 glowing(vec4 below_it, float amount) {
    vec3 light = lamp_light();
    return mix(vec4(below_it.rgb + light * amount, below_it.a), mix(below_it, vec4(light, 1.0), clamp(0.80 * amount, 0.0, 1.0)), iLight);
}

vec4 house(int layer) {
    float half_width = 0.88 * size.z, high = 2.0 * size.w, y = place.y + size.w, soft = edge_softness(layer);
    float eaves = 0.52 * high, rise = high - eaves, from_edge = half_width - abs(place.x);
    float roof = trait.w > 0.55 ? eaves + rise * from_edge / half_width : eaves + min(0.78 * rise, 1.5 * from_edge);
    float walls = within(place.x, 0.92 * half_width, soft) * below(eaves + 0.1, y, soft);
    float cover = max(walls, below(roof, y, soft) * within(place.x, half_width, soft) * smoothstep(-soft, soft, y - eaves + 0.3));
    float chimney = within(place.x - 0.4 * half_width, 0.4, soft) * below(high + 0.1, y, soft) * smoothstep(0.0, 0.5, y - eaves);
    cover = max(cover, chimney) * smoothstep(-0.3, 0.5, y);
    vec3 color = with_ground_mist(layer_color(layer, across) * mix(0.80, 0.965, iLight), 0.40 * (high - y), layer);
    vec2 pane = vec2(place.x / (0.52 * half_width), (y - 0.30 * high) / 1.0);
    float column = clamp(round(pane.x), -1.0, 1.0);
    ivec2 seed = ivec2(int(trait.y * 4096.0), int(column) + 5);
    float burning = hash(seed) < 0.55 ? trait.x * mix(0.35, 1.0, hash(seed + 7)) : 0.0;
    float from_middle = (pane.x - column) * 0.52 * half_width + mix(-0.7, 0.7, hash(seed + 11));
    float window = within(from_middle, mix(0.50, 0.90, hash(seed + 13)), 1.4 * soft) * smoothstep(-1.4 * soft, 1.4 * soft, 0.90 - abs(pane.y)) * burning;
    return glowing(vec4(color, 1.0) * cover, 1.0 * window);
}

vec4 light_in_mist() {
    float r = length(place / size.zw), core = exp(-r * r * 160.0), halo = pow(max(1.0 - r, 0.0), 3.0);
    float amount = trait.y * (core * trait.x * 1.1 + halo * mix(0.34, 0.50, iLight) * (0.6 + 0.4 * param_mist));
    return glowing(vec4(0.0), amount);
}

vec4 reflection() {
    vec2 p = place / size.zw;
    float ripples = free_noise(vec2(place.x * 0.10, place.y * 0.9 + 0.6 * iTime));
    float amount = trait.y * exp(-3.0 * p.x * p.x) * exp(-1.6 * max(1.0 - p.y, 0.0)) * smoothstep(1.0, 0.8, abs(p.y)) * (0.15 + ripples);
    return glowing(vec4(0.0), 0.9 * amount);
}

vec4 bridge(int layer) {
    bool mirrored = place.y < 0.0;
    float y = abs(place.y), soft = edge_softness(layer), x = place.x;
    if (mirrored) {
        x += 1.6 * (free_noise(vec2(place.x * 0.05, place.y * 1.7 + 0.9 * iTime)) - 0.5);
        soft += 0.05 * y;
    }
    float from_pier = abs(fract(x / ARCH + 0.5) - 0.5) * ARCH, from_crown = 0.5 * ARCH - from_pier;
    float opening = 8.6 * sqrt(max(1.0 - pow(from_crown / 11.6, 2.0), 0.0));
    float cover = below(DECK_ABOVE_WATER + 1.2 - 0.16 * max(abs(x) - ARCHES_HALF_LENGTH, 0.0), y, soft);
    cover *= mirrored ? 0.55 * smoothstep(ARCHES_HALF_LENGTH + 2.0, ARCHES_HALF_LENGTH - 6.0, abs(x)) : 1.0;
    cover *= abs(x) < ARCHES_HALF_LENGTH ? smoothstep(-soft, soft, y - opening) : 1.0;
    vec3 color = with_ground_mist(layer_color(layer, across) * mix(0.9, 0.98, iLight), 1.1 * (DECK_ABOVE_WATER - y), layer);
    vec4 stone = vec4(color, 1.0) * cover;
    float to_lamp = x - (clamp(floor(x / METERS_BETWEEN_LAMPS), -2.0, 1.0) + 0.5) * METERS_BETWEEN_LAMPS;
    float d = length(vec2(to_lamp, y - DECK_ABOVE_WATER - 5.0));
    float lamp = exp(-d * d * 2.5) + 0.26 * pow(max(1.0 - d / 11.0, 0.0), 3.0);
    float streak = exp(-to_lamp * to_lamp * 0.9) * smoothstep(7.0, 15.0, y) * smoothstep(24.0, 18.0, y);
    return glowing(stone, mirrored ? 0.55 * streak : 0.8 * lamp);
}

vec4 church(int layer) {
    float soft = edge_softness(layer), x = place.x, y = place.y + size.w;
    float spire = 19.0 + 14.0 * (1.0 - abs(x + 6.0) / 3.1), nave = 7.5 + min(5.5, 1.1 * (11.5 - abs(x - 3.5) * 1.35));
    float tower = within(x + 6.0, 2.8, soft) * below(19.2, y, soft);
    float roof = within(x + 6.0, 3.1, soft) * below(spire, y, 2.0 * soft) * step(18.5, y);
    float hall = within(x - 3.5, 8.0, soft) * below(nave, y, soft);
    float cover = max(max(tower, roof), hall) * smoothstep(0.0, 1.0, y);
    vec3 color = with_ground_mist(layer_color(layer, across) * mix(0.80, 0.955, iLight), 0.35 * (19.0 - y), layer);
    float lit_wall = exp(-0.012 * dot(vec2(x + 6.0, y - 11.0), vec2(x + 6.0, 0.5 * (y - 11.0)))) * cover;
    return glowing(vec4(color, 1.0) * cover, 0.075 * lit_wall);
}

vec4 lonely_lamp(int layer) {
    float soft = edge_softness(layer), x = place.x, y = place.y + LAMP_POST - 1.0;
    float post = within(x, 0.10, soft) * below(LAMP_POST, y, soft) * smoothstep(-0.4, 0.2, y);
    float hut = within(x + 6.0, 1.9, soft) * below(2.6 + 0.35 * (x + 6.0), y, soft) * smoothstep(-0.5, 0.3, y);
    vec4 dark = vec4(layer_color(layer, across) * mix(0.85, 0.97, iLight), 1.0) * max(post, hut);
    float down = LAMP_POST - y, d = length(vec2(x, down));
    float bulb = exp(-d * d * 9.0), halo = pow(max(1.0 - d / 7.0, 0.0), 3.0);
    float cone = smoothstep(0.62 * down + 0.5, 0.15 * down, abs(x)) * smoothstep(0.0, 0.8, down) * exp(-0.25 * down) * smoothstep(-0.8, 0.4, y);
    float pool = exp(-pow(x / 4.5, 2.0) - pow((y - 0.0) / 0.55, 2.0));
    return glowing(dark, 0.9 * bulb + 0.22 * halo + 0.14 * cone + 0.20 * pool);
}

vec4 wires(int layer) {
    float present = smoothstep(0.42, 0.58, along_track(world.x, 1650.0, 120)) * (1.0 - forest_at(world.x));
    float u = fract(world.x / METERS_BETWEEN_POLES), top = GROUND[layer] + POLE_HEIGHT;
    float from_pole = (u < 0.5 ? u : u - 1.0) * METERS_BETWEEN_POLES, sag = 1.7 * 4.0 * u * (1.0 - u);
    float cover = 0.0;
    for (int i = 0; i < 3; i++) {
        float wire = top - 0.3 - 0.75 * float(i) - sag * (1.0 + 0.04 * float(i));
        cover = max(cover, 0.42 * smoothstep(1.4 * pixel_meters, 0.4 * pixel_meters, abs(world.y - wire)));
    }
    float soft = 2.0 * pixel_meters;
    float pole = within(from_pole, 0.11, soft) * below(top + 0.4, world.y, soft) * smoothstep(-1.0, 5.0, world.y - GROUND[layer]);
    for (int i = 0; i < 3; i++) pole = max(pole, within(from_pole, 0.7, soft) * smoothstep(0.10 + soft, 0.10, abs(world.y - top + 0.3 + 0.75 * float(i))) * 0.7);
    return vec4(mix(layer_color(layer, across), mist_color(across), 0.30), 1.0) * max(cover, pole) * present;
}

vec4 mist(int layer) {
    float profile = 1.0 - place.y * place.y;
    float cell = max(60.0, 0.16 * DISTANCE[layer]);
    int cells = int(round(TRACK_METERS / cell));
    float wisps = smooth_noise(vec2(world.x / TRACK_METERS * float(cells), place.y * 1.3 + float(layer) * 7.0), cells);
    float most = layer >= HEDGES ? 0.16 : layer == MEADOWS ? 0.30 : 0.44;
    float amount = profile * profile * most * param_mist * smoothstep(0.1, 0.9, wisps);
    return vec4(mist_color(across), 1.0) * min(amount, 0.9);
}

void main() {
    int layer = what.y;
    across = (2.0 * gl_FragCoord.x - iResolution.x) / iResolution.y;
    pixel_meters = 2.0 / iResolution.y / screen_per_meter(layer);
    vec4 color = vec4(0.0);
    switch (what.x) {
        case GROUND_PLANE: color = ground_plane(); break;
        case REFLECTION: color = reflection(); break;
        case BRIDGE: color = bridge(layer); break;
        case TERRAIN: color = terrain(layer); break;
        case CHURCH_TOWER: color = church(layer); break;
        case TREE: color = tree(layer); break;
        case HOUSE: color = house(layer); break;
        case LIGHT: color = light_in_mist(); break;
        case LONELY: color = lonely_lamp(layer); break;
        case WIRES: color = wires(layer); break;
        case MIST: color = mist(layer); break;
    }
    result = vec4(color.rgb + grain(gl_FragCoord.xy) * color.a, color.a);
}
