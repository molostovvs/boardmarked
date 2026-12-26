#include "ground.glsl"
const vec2 WIND = vec2(-0.80, -0.60);
const float WIND_SPEED = 0.028;
const int OCTAVES = 8;

float flowing_noise(vec2 p, int period, float turn) {
    vec2 cell = floor(p), f = p - cell;
    ivec2 c = ivec2(cell);
    vec4 corners;
    for (int i = 0; i < 4; i++) {
        ivec2 corner = ivec2(i & 1, i >> 1);
        ivec2 id = c + corner;
        id.x = ((id.x % period) + period) % period;
        float angle = TAU * hash(id) + turn;
        corners[i] = dot(vec2(cos(angle), sin(angle)), f - vec2(corner));
    }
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

float lake_behind_the_saddle(vec2 place) {
    float shore = 6.25 + 0.10 * sin(1.9 * place.x);
    return smoothstep(-0.85, 0.15, place.y - shore) * smoothstep(13.0, 8.0, place.y) * smoothstep(0.2, 1.6, place.x);
}

void mainImage(out vec4 height, in vec2 fragCoord) {
    vec2 place = ground_of_map(fragCoord / iResolution.xy), flow = around_the_peaks(place);
    float t = loop_angle();
    float footprint = 2.0 / 1440.0 * place.y * place.y / (FOCAL_LENGTH * CAMERA_HEIGHT);
    float frequency = 0.30, strength = 0.30, sum = 0.0, warp = 0.0;
    for (int i = 0; i < OCTAVES; i++) {
        float stretch = mix(1.0, 0.65, float(i) / float(OCTAVES - 1));
        int cells = int(round(WIND_SPEED * LOOP_SECONDS * frequency * stretch));
        vec2 q = vec2(flow.x * stretch, flow.y + warp) * frequency + float(i) * vec2(3.7, 11.3);
        q.x -= iTime / LOOP_SECONDS * float(cells);
        float turns = round(3.0 * sqrt(frequency / 0.30)) * 4.0;
        float n = flowing_noise(q, cells, turns * t * (i % 2 == 0 ? 1.0 : -1.0));
        n = mix(n, 2.2 * sqrt(n * n + 0.004) - 0.55, 0.45);
        float visible = exp(-pow(footprint * frequency * 1.5, 2.0));
        sum += strength * visible * n;
        warp += 0.35 * n / frequency;
        frequency *= 2.03;
        strength *= 0.55;
    }
    float breath = 0.06 * sin(5.0 * t) + 0.04 * sin(8.0 * t + 1.0);
    height = vec4(0.05 + 0.25 * param_level + breath + sum + (0.30 + 0.10 * sin(7.0 * t)) * lake_behind_the_saddle(place), sum, broad_ground(place), 1.0);
}
