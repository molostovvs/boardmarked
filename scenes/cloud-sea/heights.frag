#include "ground.glsl"
const vec2 WIND = vec2(-0.80, -0.60);
const float WIND_SPEED = 0.028;
const int OCTAVES = 8;
const float LEAST_VISIBLE = 0.01;

float flowing_noise(vec2 p, float period, float turn) {
    vec2 cell = floor(p), f = p - cell, columns = vec2(cell.x, cell.x + 1.0);
    columns -= period * floor(columns / period + 0.5 / period);
    vec4 angles = TAU * hash_of_corners(ivec2(columns), int(cell.y)) + turn;
    vec4 corners = cos(angles) * vec4(f.x, f.x - 1.0, f.x, f.x - 1.0) + sin(angles) * vec4(f.yy, f.yy - 1.0);
    vec2 s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(corners.x, corners.y, s.x), mix(corners.z, corners.w, s.x), s.y);
}

const int OBSTACLES = 7;
const vec3 OBSTACLE[OBSTACLES] = vec3[](
    vec3(-10.5, 19.0, 2.4), vec3(3.4, 15.0, 1.5), vec3(-2.7, 9.2, 1.1), vec3(2.0, 6.2, 0.8), vec3(5.3, 6.1, 1.3), vec3(-0.7, 4.2, 0.22), vec3(-3.4, 3.3, 0.6));

vec2 along_and_across_the_wind(vec2 place) { return vec2(dot(place, WIND), dot(place, vec2(-WIND.y, WIND.x))); }

vec2 around_the_peaks(vec2 place) {
    vec2 here = along_and_across_the_wind(place), flow = here;
    for (int i = 0; i < OBSTACLES; i++) {
        vec2 d = here - along_and_across_the_wind(OBSTACLE[i].xy);
        float area = OBSTACLE[i].z * OBSTACLE[i].z;
        flow += area * vec2(d.x, -d.y) / max(dot(d, d), area);
    }
    return flow;
}

const int MASSIF_WITH_SADDLE = 5, LEAPS = 4;
const float SHORE = 6.45, DEPTH_OF_THE_FALL = 0.24, HALF_WIDTH_OF_THE_FALL = 0.066, LEAP = 0.11, STEEPEST_FALL = 0.7;

float ground_of_the_saddle(vec2 place) { return texture(iChannel0, texture_of_sheet(MASSIF_WITH_SADDLE, sheet_of_place(MASSIF_WITH_SADDLE, place), iChannelResolution[0].xy)).x; }

float sheet_over_the_rocks(vec2 place) {
    float top = VALLEY;
    for (int i = 0; i < LEAPS; i++) {
        float upstream = LEAP * float(i);
        top = max(top, ground_of_the_saddle(place + vec2(SADDLE_DIRECTION, 1.0) * upstream) - STEEPEST_FALL * upstream);
    }
    return top + DEPTH_OF_THE_FALL;
}

float aside_of_the_fall(vec2 place) {
    float fallen = max(SHORE - place.y, 0.0);
    return (place.x / place.y - SADDLE_DIRECTION + 0.025 * fallen) / (HALF_WIDTH_OF_THE_FALL * (1.0 - 0.12 * fallen));
}

float veils_of_the_fall(vec2 place, float swell) {
    vec2 q = vec2(-1.5 * place.y, 2.6 * aside_of_the_fall(place) + 5.0 * swell);
    float wide = flowing_noise(q - vec2(iTime / LOOP_SECONDS * 150.0, 0.0), 150.0, 0.0);
    float fine = flowing_noise(q * 2.3 - vec2(iTime / LOOP_SECONDS * 380.0, 7.0), 380.0, 0.0);
    return wide + 0.6 * fine;
}

float fall_over_the_saddle(vec2 place, float swell, float level) {
    float aside = aside_of_the_fall(place);
    if (abs(aside) > 2.0 || place.y > 11.0) return LOWEST;
    float lake = level + 0.3 * swell - 0.5 * smoothstep(7.5, 11.0, place.y);
    float sheet = min(lake, sheet_over_the_rocks(place) + 0.5 * swell + 1.2 * smoothstep(SHORE - 0.3, SHORE + 0.9, place.y));
    return sheet - DEPTH_OF_THE_FALL * aside * aside * (1.0 - smoothstep(SHORE - 0.2, SHORE + 0.4, place.y)) - 2.0 * (1.0 - smoothstep(4.2, 5.2, place.y));
}

void mainImage(out vec4 height, in vec2 fragCoord) {
    vec2 place = ground_of_map(fragCoord / iResolution.xy), flow = around_the_peaks(place);
    float t = loop_angle();
    float footprint = 1.8 / iResolution.y * pow(place.y, 1.0 + ROWS_THIN_OUT);
    float frequency = 0.30, strength = 0.30 * mix(0.8, 1.0, smoothstep(1.5, 6.0, place.y)), sum = 0.0, warp = 0.0;
    for (int i = 0; i < OCTAVES; i++) {
        float visible = exp(-pow(footprint * frequency * 1.5, 2.0));
        if (visible < LEAST_VISIBLE) break;
        float stretch = mix(1.0, 0.65, float(i) / float(OCTAVES - 1));
        float cells = round(WIND_SPEED * LOOP_SECONDS * frequency * stretch);
        vec2 q = vec2(flow.x * stretch, flow.y + warp) * frequency + float(i) * vec2(3.7, 11.3);
        q.x -= iTime / LOOP_SECONDS * cells;
        float turns = round(5.0 * sqrt(frequency / 0.30));
        float n = flowing_noise(q, cells, turns * t * (i % 2 == 0 ? 1.0 : -1.0));
        n = mix(n, 2.2 * sqrt(n * n + 0.004) - 0.55, 0.45);
        sum += strength * visible * n;
        warp += 0.27 * n / frequency;
        frequency *= 2.03;
        strength *= 0.55;
    }
    float breath = 0.06 * sin(5.0 * t) + 0.04 * sin(8.0 * t + 1.0);
    float sea = 0.05 + 0.25 * param_level + breath + sum;
    float fall = fall_over_the_saddle(place, sum, 0.50 + 0.13 * sin(7.0 * t) + 0.10 * param_level), pours = smoothstep(0.0, 0.24, fall - sea);
    float veils = pours > 0.0 ? veils_of_the_fall(place, sum) : 0.0;
    height = vec4(max(sea, fall + 0.10 * pours * veils), pours, texelFetch(iChannel0, ivec2(fragCoord), 0).z, veils);
}
