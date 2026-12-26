layout(location = 0) in vec2 place;
layout(location = 1) in vec2 world;
layout(location = 2) flat in ivec2 what;
layout(location = 3) flat in vec4 trait;
layout(location = 4) in float wisps_here;
layout(location = 0) out vec4 result;

#include "kinds.glsl"

const float MIST_TILE_WIDTH = 8.0, MEADOWS_IN_A_TILE = 10.0;

float pixel_meters, across;

float noise_on_track(vec2 meters, float cell) { return smooth_noise(meters / cell, int(round(TRACK_METERS / cell))); }

float flowing_noise(vec2 p, int rows_in_a_loop) {
    p.y += iTime / LOOP_SECONDS * float(rows_in_a_loop);
    vec2 left = floor(p), f = p - left;
    ivec2 c = ivec2(left) + ivec2(4096, 64 * rows_in_a_loop);
    int row = c.y % rows_in_a_loop, next = (c.y + 1) % rows_in_a_loop;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(ivec2(c.x, row)), hash(ivec2(c.x + 1, row)), f.x), mix(hash(ivec2(c.x, next)), hash(ivec2(c.x + 1, next)), f.x), f.y);
}

float below(float line, float y, float softness) { return smoothstep(-softness, softness, line - y); }

float within(float x, float half_width, float softness) { return smoothstep(-softness, softness, half_width - abs(x)); }

vec3 in_mist(vec3 color, float height, int layer) {
    float far = DISTANCE[layer] / mix(9000.0, 6200.0, iLight);
    float lying = FOG_DEPTH[layer] * mix(1.0, 1.25, iLight) * exp(-max(height - GROUND[layer], 0.0) / FOG_HEIGHT[layer]) * (0.45 + 1.1 * wisps_here);
    return mix(mist_color(across), color, exp(-(far + lying) * param_mist));
}

vec4 lit(vec4 below_it, vec3 light) {
    vec3 faint = below_it.rgb + light * 0.16 * (below_it.a + 0.2);
    return vec4(mix(below_it.rgb + light, faint, iLight), below_it.a);
}

float treeline(float meters, int layer) {
    if (layer != FAR_HILLS && layer != HILLS) return 0.0;
    float cover = smoothstep(0.30, 0.70, along_track(meters, 440.0, 60 + layer));
    return cover * (5.0 + 5.0 * along_track(meters, 11.0, 80 + layer) + 3.0 * along_track(meters, 4.8, 90 + layer));
}

vec4 terrain(int layer) {
    float line = treeline(world.x, layer), down = line - place.y;
    float cover = below(line, place.y, 1.2 * pixel_meters);
    float cell = layer <= FAR_HILLS ? 440.0 : layer == HILLS ? 220.0 : 88.0;
    float meadows = textureLod(iChannel1, vec2(world.x + 1.5 * down, 3.5 * down) / (MEADOWS_IN_A_TILE * cell), 0.0).g - 0.5;
    vec3 meadow = ink() * mix(1.7, 1.12, iLight) * (1.0 + mix(0.9, 0.16, iLight) * 1.6 * meadows);
    vec3 color = layer <= HILLS ? ink() : mix(meadow, ink(), smoothstep(3.0, 0.0, down));
    return vec4(in_mist(color, place.y + world.y, layer), 1.0) * cover;
}

float moon_on_water(vec2 p, vec2 meters) {
    float down = HORIZON - p.y, wide = 0.05 + 0.30 * down;
    float d = (p.x - disk_across()) / wide;
    if (abs(d) > 2.4) return 0.0;
    float x = p.x / (0.10 + down), y = log(down);
    float waves = 0.42 * flowing_noise(vec2(9.0 * x, 46.0 * y), 660) + 0.33 * flowing_noise(vec2(19.0 * x + 3.0 * y, 97.0 * y), 1200)
        + 0.25 * flowing_noise(vec2(37.0 * x - 5.0 * y, 190.0 * y), 1500);
    return exp(-d * d) * (0.16 + 1.9 * smoothstep(0.52, 0.86, waves));
}

vec3 water(vec2 p, vec2 meters) {
    float down = height_on_screen(PLAIN, FIELDS) - p.y;
    float ripples = 0.6 * flowing_noise(vec2(p.x * 7.0, 40.0 * log(max(down + 0.12, 0.01))), 300) + 0.4 * flowing_noise(vec2(p.x * 19.0, 95.0 * log(max(down + 0.12, 0.01))), 540) - 0.5;
    float broad = noise_on_track(meters * vec2(1.0, 1.7), 88.0) - 0.5;
    vec3 high_sky = mix(vec3(0.050, 0.064, 0.090), vec3(0.878, 0.896, 0.906), iLight);
    vec3 color = mix(mist_color(across), high_sky, smoothstep(-0.05, 0.45, down));
    float mirrored_woods = 0.75 * smoothstep(0.17, 0.0, down + 0.05 * ripples + 0.09 * broad);
    color = mix(color, mix(ink(), mist_color(across), 0.42), mirrored_woods);
    color *= 1.0 + mix(0.30, 0.035, iLight) * (ripples + broad);
    return color + mix(vec3(0.30, 0.33, 0.35), vec3(0.060, 0.050, 0.030), iLight) * moon_on_water(p, meters);
}

vec4 ground_plane() {
    float away = distance_on_plain(place.y), k = FOCAL_LENGTH / away, moving = TRAIN_SPEED * iTimeDelta;
    vec2 meters = vec2(train() + place.x / k, away);
    float broad = noise_on_track(meters, 66.0), middle = noise_on_track(meters, 13.2), fine = noise_on_track(meters * vec2(1.0, 0.5), 2.2);
    float tufts = (noise_on_track(meters * vec2(1.0, 0.4), 0.55) - 0.5) * smoothstep(0.55, 0.15, moving) * smoothstep(140.0, 60.0, away);
    float bank = 30.0 * (broad - 0.5) + 12.0 * (middle - 0.5) + 2.0 * (fine - 0.5) + 3.0 * tufts;
    float river = RIVER_HALF_WIDTH - abs(from_place(meters.x + 0.25 * (away - 200.0), RIVER)) + bank;
    float lake = min(LAKE_HALF_WIDTH - abs(from_place(meters.x, LAKE)), LAKE_LENGTH - away) + bank;
    float pools = 40.0 * (0.55 * noise_on_track(meters * vec2(1.0, 1.4) + vec2(0.0, 31.0), 60.0) + 0.30 * middle + 0.15 * fine - 0.655) + 3.0 * (fine - 0.5) + 5.0 * tufts;
    float wet = max(max(river, lake), pools), soft = 1.3 + 0.5 * moving + 0.010 * away;
    float lying_mist = 1.0 - exp(-(away * mix(1.0 / 330.0, 1.0 / 260.0, iLight) * (0.55 + 0.9 * wisps(FIELDS, across))) * param_mist);
    float texture = (broad - 0.5) + 0.7 * (middle - 0.5) * smoothstep(8.0, 3.0, moving) + 0.7 * (fine - 0.5) * smoothstep(1.2, 0.3, moving) * smoothstep(150.0, 50.0, away) + 0.7 * tufts;
    vec3 grass = mix(vec3(0.040, 0.050, 0.062), vec3(0.765, 0.788, 0.790), iLight) * (1.0 + mix(1.0, 0.20, iLight) * texture);
    grass *= 1.0 - mix(0.40, 0.05, iLight) * smoothstep(-14.0, 0.0, wet);
    vec3 color = wet < -soft ? grass : mix(grass, water(place, meters), smoothstep(-soft, soft, wet));
    color = mix(color, mist_color(across), lying_mist);
    return vec4(color, 1.0) * smoothstep(0.0, 0.05, height_on_screen(PLAIN, VALLEY) - place.y);
}

float coverage(vec2 meters, float bias) {
    int sprite = int(trait.z), cell = sprite % 6;
    vec2 q = vec2(0.5 + trait.w * meters.x / trait.x * SPRITE_HEIGHT, SPRITE_GROUND + (meters.y - trait.y) / trait.x * SPRITE_HEIGHT);
    if (q.x <= 0.0 || q.x >= 1.0 || q.y <= 0.0 || q.y >= 1.0) return 0.0;
    vec2 uv = (vec2(cell % 3, 1 - cell / 3) + q) / vec2(3.0, 2.0);
    float pixels = 384.0 * SPRITE_HEIGHT * pixel_meters / trait.x;
    float standing_in_grass = smoothstep(SPRITE_GROUND, sprite >= 12 && sprite <= 14 ? 0.13 : 0.05, q.y);
    standing_in_grass *= smoothstep(0.0, 0.06, min(q.x, 1.0 - q.x));
    return standing_in_grass * textureLod(iChannel0, uv, log2(max(pixels, 0.5)) + bias)[sprite / 6];
}

vec4 tree(int layer) {
    float smear = min(meters_of_motion_blur(), 12.0), pixels = smear / pixel_meters;
    float softer = layer == EMBANKMENT ? 3.0 : layer == NEAR_TREES ? 1.3 : layer == HEDGES ? 0.7 : 0.0, cover = 0.0;
    int samples = clamp(int(pixels / 2.2), 1, 5);
    for (int i = 0; i < samples; i++)
        cover += coverage(place + vec2(((float(i) + 0.5) / float(samples) - 0.5) * smear, 0.0), max(softer, log2(max(pixels / float(samples), 1.0))));
    if (cover == 0.0) return vec4(0.0);
    cover = min(1.12 * cover / float(samples), 1.0);
    return vec4(in_mist(ink(), place.y, layer), 1.0) * cover;
}

vec3 lamp_light(float whiter) { return mix(param_lamps, vec3(1.0, 0.93, 0.80), whiter); }

vec4 house(int layer) {
    float half_width = trait.x, high = trait.y, soft = 1.1 * pixel_meters, y = place.y - world.x, x = place.x;
    bool gable_end = trait.w > 0.58;
    float eaves = (gable_end ? 0.50 : 0.46) * high, overhang = half_width + 0.45, from_edge = overhang - abs(x);
    float roof = gable_end ? eaves - 0.3 + (high - eaves) * from_edge / overhang : eaves - 0.2 + min(high - eaves, 1.15 * from_edge);
    float walls = within(x, half_width, soft) * below(eaves + 0.3, y, soft);
    float roofs = below(roof, y, soft) * smoothstep(-soft, soft, y - eaves + 0.35) * step(abs(x), overhang + 1.0);
    float chimney = within(x - 0.35 * half_width, 0.42, soft) * below(high + 0.7, y, soft) * step(eaves, y);
    float cover = max(max(walls, roofs), chimney) * smoothstep(-0.8, 0.8, y);
    vec3 tiles = ink() * mix(1.9, 1.10, iLight);
    vec3 color = in_mist(mix(ink(), tiles, roofs * step(eaves - 0.2, y)), PLAIN + 1.5 + y, layer);
    vec3 light = vec3(0.0);
    ivec2 seed = ivec2(int(trait.w * 8192.0), 3);
    for (int i = 0; i < 4; i++) {
        bool attic = i == 3;
        if (hash(seed + ivec2(0, i)) > (attic ? (gable_end ? 0.45 : 0.0) : 0.60) || trait.z == 0.0) continue;
        vec2 middle = attic ? vec2(0.0, eaves + 0.9) : vec2((float(i) - 1.0) * 0.58 * half_width + mix(-0.4, 0.4, hash(seed + ivec2(1, i))), 0.44 * eaves);
        vec2 d = vec2(x, y) - middle;
        float strength = mix(0.35, 1.0, hash(seed + ivec2(2, i)));
        float pane = within(d.x, attic ? 0.42 : mix(0.45, 0.80, hash(seed + ivec2(3, i))), 0.9 * soft) * within(d.y, attic ? 0.5 : 0.75, 0.9 * soft);
        float bars = 1.0 - 0.45 * within(d.x, 0.05, soft) - 0.25 * within(d.y - 0.2, 0.05, soft);
        float r2 = dot(d, d);
        float bloom = 0.42 * exp(-r2 / 1.8) + 0.18 * exp(-r2 / 9.0) + 0.055 * exp(-r2 / 40.0);
        float on_wet_ground = 0.30 * exp(-d.x * d.x / 1.6) * exp(-max(-y, 0.0) / 1.9) * smoothstep(0.3, -0.5, y);
        light += strength * (lamp_light(0.25) * pane * bars + param_lamps * (bloom + on_wet_ground));
    }
    float fading = smoothstep(ROOM_FOR_GLOW, 0.5 * ROOM_FOR_GLOW, max(abs(x) - half_width, max(y - high, -y)));
    return lit(vec4(color, 1.0) * cover, 0.95 * light * fading);
}

vec4 church(int layer) {
    float soft = 1.1 * pixel_meters, x = place.x, y = place.y - PLAIN;
    float slope = max(1.0 - abs(x) / 3.5, 0.0), spire = 20.5 + 17.5 * slope * (0.72 + 0.28 * slope);
    float tower = within(x, 3.1, soft) * below(20.8, y, soft), cap = below(spire, y, 1.5 * soft) * step(20.2, y) * step(abs(x), 3.5);
    float cross = max(within(x, 0.10, soft) * below(40.0, y, soft) * step(36.0, y), within(x, 0.55, soft) * within(y - 38.8, 0.10, soft));
    float hall_x = x - 12.6, hall = within(hall_x, 9.8, soft) * below(8.0, y, soft);
    float hall_roof = below(7.8 + min(6.2, 1.5 * (10.2 - abs(hall_x))), y, soft) * smoothstep(-soft, soft, y - 7.8) * step(abs(hall_x), 10.4);
    float choir = within(x - 23.8, 2.6, soft) * below(6.2 + 2.6 * (1.0 - abs(x - 23.0) / 4.0), y, soft);
    float cover = max(max(max(tower, cap), cross), max(max(hall, hall_roof), choir)) * smoothstep(-0.8, 0.8, y);
    vec3 roof_tone = ink() * mix(1.9, 1.10, iLight);
    vec3 color = in_mist(mix(ink() * mix(1.4, 1.05, iLight), roof_tone, max(hall_roof, cap * smoothstep(-1.0, 2.0, x))), place.y + 1.5, layer);
    float flood = tower * (0.26 * exp(-y / 8.0) + 0.05) * smoothstep(-4.5, 2.5, x) + hall * 0.10 * exp(-y / 5.0);
    float belfry = max(within(abs(x) - 1.05, 0.42, soft) * smoothstep(-soft, soft, y - 15.6) * below(18.2 + 0.4 * (1.0 - abs(abs(x) - 1.05) / 0.42), y, soft), 0.0);
    flood *= 1.0 - 0.85 * belfry;
    float column = clamp(round((x - 12.6) / 4.6), -1.0, 1.0), pane_x = x - 12.6 - 4.6 * column;
    float arch = 5.6 - 1.3 * pane_x * pane_x / 0.45, pane = within(pane_x, 0.55, soft) * below(arch, y, soft) * smoothstep(-soft, soft, y - 2.3);
    vec2 d = vec2(pane_x, (y - 4.0) * 0.6);
    float bloom = 0.20 * exp(-dot(d, d) / 2.0) + 0.05 * exp(-dot(d, d) / 12.0);
    float clock = exp(-pow(length(vec2(x, y - 13.2)) / 0.85, 4.0));
    vec3 light = param_lamps * (flood * cover + 0.62 * pane + bloom * smoothstep(-3.0, 1.0, y) * step(3.2, x)) + lamp_light(0.6) * 0.34 * clock;
    return lit(vec4(color, 1.0) * cover, light);
}

vec4 far_light() {
    vec2 d = place - vec2(0.0, trait.y);
    float r = length(d) / trait.x, core = exp(-dot(d, d) / pow(1.25 * pixel_meters + 0.35, 2.0)), halo = pow(max(1.0 - r, 0.0), 4.0);
    return lit(vec4(0.0), trait.z * (lamp_light(0.2) * 0.75 * core + param_lamps * 0.20 * halo));
}

vec4 lamp(int layer) {
    float soft = 1.1 * pixel_meters, x = place.x, y = place.y - PLAIN, down = LAMP_POST - y;
    float post = within(x, 0.09, soft) * 0.8 * below(LAMP_POST, y, soft) * smoothstep(-0.2, 0.8, y);
    float d2 = x * x + down * down;
    float bulb = exp(-d2 / 0.12), halo = 0.36 * exp(-d2 / 1.8) + 0.17 * exp(-d2 / 12.0) + 0.055 * exp(-d2 / 48.0);
    float half_cone = 0.25 + 0.52 * down;
    float cone = down > 0.0 ? exp(-pow(x / half_cone, 2.0) * 1.6) * smoothstep(0.0, 0.7, down) * (0.30 / (0.6 + 0.55 * down)) * smoothstep(-0.5, 0.4, y) : 0.0;
    float pool = 0.20 * exp(-x * x / 14.0 - y * y / 0.30) + 0.16 * exp(-x * x / 1.4) * exp(min(y, 0.0) / 1.5) * step(y, 0.2);
    float flicker_free = mix(0.7, 1.0, trait.x);
    return lit(vec4(in_mist(ink(), place.y, layer), 1.0) * post, flicker_free * (lamp_light(0.45) * bulb + param_lamps * (halo + cone + pool)));
}

vec4 reflection() {
    float down = PLAIN - place.y, wide = 0.45 + 0.055 * down;
    float bands = flowing_noise(vec2(place.x * 0.25, down * 1.5), 420), finer = flowing_noise(vec2(place.x * 0.6, down * 3.7), 900);
    float sway = 0.35 * wide * (bands - 0.5) * smoothstep(1.0, 9.0, down);
    float x = (place.x + sway) / wide;
    float amount = exp(-x * x) * smoothstep(0.55, 3.0, down) * exp(-pow(down / 17.0, 2.0)) * mix(1.0, 0.30 + 1.3 * bands * (0.4 + finer), smoothstep(1.0, 7.0, down));
    return lit(vec4(0.0), 0.36 * mix(0.6, 1.0, trait.x) * param_lamps * amount);
}

vec4 glow() {
    float x = place.x / trait.x, y = (place.y - PLAIN) / trait.y;
    float shape = pow(max(1.0 - x * x, 0.0), 2.0) * (y > 0.0 ? exp(-3.2 * y) * smoothstep(1.0, 0.6, y) : smoothstep(-0.5, 0.0, y));
    return lit(vec4(0.0), param_lamps * 0.050 * trait.z * shape * min(param_villages, 1.2) * (0.5 + wisps(what.y, across)));
}

float line_between_poles(int span) {
    float meters = (float(span) + 0.5) * METERS_BETWEEN_POLES;
    return step(0.56, along_track(meters, 1650.0, 120)) * step(forest_at(meters) + village_at(meters, FIELDS), 0.0);
}

vec4 wires(int layer) {
    int span = int(floor(world.x / METERS_BETWEEN_POLES));
    float u = fract(world.x / METERS_BETWEEN_POLES), strung = line_between_poles(span), standing = max(strung, line_between_poles(u < 0.5 ? span - 1 : span + 1));
    if (standing == 0.0) return vec4(0.0);
    float top = PLAIN + POLE_HEIGHT;
    float from_pole = (u < 0.5 ? u : u - 1.0) * METERS_BETWEEN_POLES, sag = 1.5 * 4.0 * u * (1.0 - u), soft = 1.3 * pixel_meters + 0.5 * meters_of_motion_blur();
    float cover = 0.0;
    for (int i = 0; i < 3; i++) {
        float wire = top - 0.15 - 0.5 * abs(float(i) - 1.0) - sag * (1.0 + 0.05 * float(i));
        cover = max(cover, 0.34 * smoothstep(1.5 * pixel_meters, 0.3 * pixel_meters, abs(world.y - wire)));
    }
    float thin = min(1.0, 0.13 / soft);
    float pole = within(from_pole, 0.12, soft) * below(top, world.y, soft) * mix(thin, 1.0, 0.5);
    pole = max(pole, within(from_pole, 0.75, soft) * within(world.y - top + 0.65, 0.07, 1.3 * pixel_meters) * 0.6);
    return vec4(in_mist(ink(), world.y, layer), 1.0) * max(cover * strung, pole * standing);
}

vec4 mist(int layer) {
    float t = place.y * 0.5 + 0.5, k = screen_per_meter(layer), tiles = max(round(TRACK_METERS * k / MIST_TILE_WIDTH), 1.0);
    float along = (train() + across / k) / TRACK_METERS * tiles + 0.25 * sin(TAU * iTime / LOOP_SECONDS);
    float lumps = textureLod(iChannel1, vec2(along + 0.37 * float(layer), (layer == MOUNTAINS ? 0.25 : 0.08) * place.y + 0.29 * float(layer)), 0.0).r;
    float upper = 0.30 + 0.85 * lumps;
    float body = smoothstep(upper, upper - 0.45, t) * smoothstep(0.0, 0.25, t);
    float most = layer <= HILLS ? 0.42 : layer == HEDGES ? 0.24 : layer == MEADOWS ? 0.36 : 0.52;
    float amount = most * body * smoothstep(0.22, 0.75, lumps) * param_mist;
    return vec4(mist_color(across) * mix(1.06, 1.015, iLight), 1.0) * min(amount, 0.92);
}

vec4 embankment(int layer) {
    float smear = 0.35 + meters_of_motion_blur(), x = world.x;
    float height = EMBANKMENT_TOP - 0.45 + 0.55 * along_track(x, 12.0, 140) + 0.45 * along_track(x, 3.3, 141) * smoothstep(5.0, 1.5, smear)
        + 0.26 * along_track(x, 0.55, 142) * smoothstep(0.9, 0.45, smear);
    float cover = smoothstep(-0.16, 0.16, height - world.y);
    float blades = noise_on_track(vec2(x, world.y * 0.6), 1.1) - 0.5, tufts = noise_on_track(vec2(x, world.y * 2.0), 3.3) - 0.5;
    vec3 color = mix(vec3(0.021, 0.027, 0.034), vec3(0.480, 0.525, 0.545), iLight) * (1.0 + mix(0.9, 0.12, iLight) * (0.5 * blades * smoothstep(1.2, 0.3, smear) + tufts));
    color = mix(color, mist_color(across), 0.04 + 0.16 * smoothstep(0.35, -0.1, height - world.y));
    return vec4(color, 1.0) * cover;
}

void main() {
    int layer = what.y;
    across = (2.0 * gl_FragCoord.x - iResolution.x) / iResolution.y;
    pixel_meters = 2.0 / iResolution.y / screen_per_meter(layer);
    vec4 color = vec4(0.0);
    switch (what.x) {
        case GROUND_PLANE: color = ground_plane(); break;
        case TERRAIN: color = terrain(layer); break;
        case GLOW: color = glow(); break;
        case REFLECTION: color = reflection(); break;
        case TREE: color = tree(layer); break;
        case CHURCH_HOUSE: color = church(layer); break;
        case HOUSE: color = house(layer); break;
        case LIGHT: color = far_light(); break;
        case LAMP: color = lamp(layer); break;
        case WIRES: color = wires(layer); break;
        case MIST: color = mist(layer); break;
        case BANK: color = embankment(layer); break;
    }
    result = vec4(color.rgb + grain(gl_FragCoord.xy) * color.a, color.a);
}
