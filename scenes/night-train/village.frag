#include "land.glsl"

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
    vec3 color = in_mist(mix(ink(), tiles, roofs * step(eaves - 0.2, y)), PLAIN + 1.5 + y);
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
    vec3 color = in_mist(mix(ink() * mix(1.4, 1.05, iLight), roof_tone, max(hall_roof, cap * smoothstep(-1.0, 2.0, x))), place.y + 1.5);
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

vec4 lamp(int layer) {
    float soft = 1.1 * pixel_meters, x = place.x, y = place.y - PLAIN, down = LAMP_POST - y;
    float post = within(x, 0.09, soft) * 0.8 * below(LAMP_POST, y, soft) * smoothstep(-0.2, 0.8, y);
    float d2 = x * x + down * down;
    float bulb = exp(-d2 / 0.12), halo = 0.36 * exp(-d2 / 1.8) + 0.17 * exp(-d2 / 12.0) + 0.055 * exp(-d2 / 48.0);
    float half_cone = 0.25 + 0.52 * down;
    float cone = down > 0.0 ? exp(-pow(x / half_cone, 2.0) * 1.6) * smoothstep(0.0, 0.7, down) * (0.30 / (0.6 + 0.55 * down)) * smoothstep(-0.5, 0.4, y) : 0.0;
    float pool = 0.20 * exp(-x * x / 14.0 - y * y / 0.30) + 0.16 * exp(-x * x / 1.4) * exp(min(y, 0.0) / 1.5) * step(y, 0.2);
    float flicker_free = mix(0.7, 1.0, trait.x);
    return lit(vec4(in_mist(ink(), place.y), 1.0) * post, flicker_free * (lamp_light(0.45) * bulb + param_lamps * (halo + cone + pool)));
}

vec4 reflection() {
    float down = PLAIN - place.y, wide = 0.45 + 0.055 * down;
    float bands = flowing_noise(vec2(place.x * 0.25, down * 1.5), 420), finer = flowing_noise(vec2(place.x * 0.6, down * 3.7), 900);
    float sway = 0.35 * wide * (bands - 0.5) * smoothstep(1.0, 9.0, down);
    float x = (place.x + sway) / wide;
    float amount = exp(-x * x) * smoothstep(0.55, 3.0, down) * exp(-pow(down / 17.0, 2.0)) * mix(1.0, 0.30 + 1.3 * bands * (0.4 + finer), smoothstep(1.0, 7.0, down));
    return lit(vec4(0.0), 0.36 * mix(0.6, 1.0, trait.x) * param_lamps * amount);
}

void main() {
    int layer = what.y;
    vec4 color = vec4(0.0);
    switch (what.x) {
        case GLOW: color = glow(); break;
        case REFLECTION: color = reflection(); break;
        case TREE: color = tree(); break;
        case CHURCH_HOUSE: color = church(layer); break;
        case HOUSE: color = house(layer); break;
        case LAMP: color = lamp(layer); break;
    }
    draw(color);
}
