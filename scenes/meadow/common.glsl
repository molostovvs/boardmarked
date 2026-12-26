const float TAU = 6.2831853, LOOP_SECONDS = 1800.0, WAVES_PER_LOOP = 2300.0;
const float HORIZON = -0.06, FOCAL_LENGTH = 1.5, EYE_HEIGHT = 1.55;
const float MOON_SIDE = 0.85;
const vec3 PAPER = vec3(0.957, 0.945, 0.910), STRAW = vec3(0.86, 0.79, 0.60);
const vec3 NIGHT_MIST = vec3(0.106, 0.136, 0.144), DAY_MIST = vec3(0.925, 0.915, 0.868);
const vec2 WIND_WAY = vec2(0.93, -0.37);

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }
float aspect() { return iResolution.x / iResolution.y; }

vec4 random(uvec2 seed) {
    uvec4 v = uvec4(seed, seed.x * 3u + 11u, seed.y * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzxy * v.wxyz;
        v ^= v >> 16u;
    }
    return vec4(v) / 4294967296.0;
}

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float mix_of_corners(ivec2 low, ivec2 high, vec2 f) {
    uvec4 n = (uvec4(low.x, high.x, low.x, high.x) * 1597334673u) ^ (uvec4(low.yy, high.yy) * 3812015801u);
    n *= 1597334673u;
    n ^= n >> 15;
    vec4 corners = vec4(n * 2246822519u >> 8);
    f = f * f * (3.0 - 2.0 * f);
    vec2 across = mix(corners.xz, corners.yw, f.x);
    return mix(across.x, across.y, f.y) / 16777216.0;
}

float smooth_noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    return mix_of_corners(cell, cell + 1, fract(p));
}

int less_than_two_periods(int x, int period) { return x < period ? x : x - period; }

float travelling_noise(vec2 p, float cells_per_loop, float seconds) {
    int period = int(cells_per_loop);
    p.x += (1.0 - seconds / LOOP_SECONDS) * cells_per_loop;
    ivec2 cell = ivec2(floor(p));
    int here = less_than_two_periods(cell.x, period), next = less_than_two_periods(here + 1, period);
    return mix_of_corners(ivec2(here, cell.y), ivec2(next, cell.y + 1), fract(p));
}

float moving_slower_than_frames(float cycles_per_second) { return 1.0 - smoothstep(0.10, 0.40, cycles_per_second * iTimeDelta); }

float wind_at(vec2 ground, float seconds) {
    vec2 p = vec2(dot(ground, WIND_WAY), dot(ground, vec2(-WIND_WAY.y, WIND_WAY.x)));
    p.x += 1.6 * sin(0.45 * p.y) + 0.7 * sin(1.1 * p.y + 1.0);
    vec2 front = mix(vec2(0.0, 1.15), vec2(0.38, 0.80), moving_slower_than_frames(0.6));
    float gust = smoothstep(front.x, front.y, travelling_noise(p / vec2(7.0, 14.0) + 300.0, 720.0, seconds));
    float waves = travelling_noise(p / vec2(2.3, 5.5) + 700.0, WAVES_PER_LOOP, seconds);
    waves = mix(0.5, waves, 0.2 + 0.8 * moving_slower_than_frames(0.5 * WAVES_PER_LOOP / LOOP_SECONDS));
    return param_wind * (0.10 + gust * (0.28 + 1.02 * waves) + 0.12 * waves);
}

float paleness(float wind) { return smoothstep(0.22, 1.05, wind); }

float moonlight(float screen_x) {
    float d = (screen_x - MOON_SIDE) / 1.25;
    return 0.42 + 0.58 * exp(-d * d);
}

vec3 grass_color(float tone, float dryness, vec3 night_tint) {
    vec3 night = param_color * night_tint * tone * (1.0 + 0.25 * dryness);
    vec3 fresh = param_color, dry = mix(param_color, STRAW, 0.75);
    vec3 day = mix(fresh, dry, dryness);
    day = tone < 0.5 ? mix(day * 0.80, mix(day, PAPER, 0.35), tone * 2.0) : mix(mix(day, PAPER, 0.35), mix(STRAW, PAPER, 0.80), tone * 2.0 - 1.0);
    return mix(night, day, iLight);
}

vec3 mist() { return mix(NIGHT_MIST, DAY_MIST, iLight); }
vec3 in_mist(vec3 behind, float above_field) { return mix(behind, mist(), 0.75 * exp(-max(above_field, 0.0) / 0.022)); }
float haze(float distance) { return 1.0 - exp(-pow(distance / 24.0, 1.35)); }

const int MOST_FIREFLIES = 24;
const vec4 FIREFLY_CHANCE[MOST_FIREFLIES] = vec4[](
    vec4(0.615631, 0.078995, 0.675945, 0.904324), vec4(0.290355, 0.074188, 0.583339, 0.911443), vec4(0.422878, 0.647382, 0.349869, 0.220660),
    vec4(0.499063, 0.368891, 0.095914, 0.465129), vec4(0.585369, 0.581837, 0.539626, 0.261163), vec4(0.004729, 0.253180, 0.925304, 0.170235),
    vec4(0.757174, 0.907468, 0.941243, 0.108135), vec4(0.058204, 0.380940, 0.679494, 0.845347), vec4(0.575134, 0.404818, 0.430026, 0.430974),
    vec4(0.911172, 0.093905, 0.479827, 0.616929), vec4(0.168743, 0.310105, 0.281409, 0.729563), vec4(0.498125, 0.858405, 0.080548, 0.132100),
    vec4(0.921784, 0.990862, 0.383429, 0.937291), vec4(0.236197, 0.074212, 0.117050, 0.488674), vec4(0.140158, 0.217001, 0.100658, 0.519561),
    vec4(0.930523, 0.486985, 0.512010, 0.122661), vec4(0.447488, 0.678949, 0.693261, 0.772042), vec4(0.098484, 0.189906, 0.353972, 0.912558),
    vec4(0.955450, 0.124013, 0.976550, 0.133026), vec4(0.367821, 0.995340, 0.943456, 0.262186), vec4(0.315616, 0.029359, 0.582480, 0.910649),
    vec4(0.242300, 0.574059, 0.451914, 0.426723), vec4(0.326021, 0.142981, 0.978410, 0.428495), vec4(0.176218, 0.740327, 0.421811, 0.863616));

vec3 firefly_home(int i, vec4 chance) {
    float z = mix(2.7, 9.0, chance.x * chance.x);
    float x = ((float(i) + 0.15 + 0.7 * chance.y) / float(max(param_fireflies, 1)) * 2.0 - 1.0) * 0.92 * aspect() * z / FOCAL_LENGTH;
    return vec3(x, 0.93 + 0.25 * chance.z, z);
}

vec3 firefly_wander(int i) {
    float t = loop_angle();
    vec3 whole = floor(18.0 + 50.0 * random(uvec2(i, 41)).xyz), phase = TAU * random(uvec2(i, 42)).xyz;
    return vec3(0.55, 0.13, 0.35) * sin(whole * t + phase) + vec3(0.16, 0.05, 0.10) * sin((whole.yzx * 3.0 + 1.0) * t + phase.zxy);
}

float firefly_pulse(vec4 chance) {
    float pulses = floor(LOOP_SECONDS / mix(4.8, 7.5, chance.w));
    float seconds = fract(iTime / LOOP_SECONDS * pulses + chance.y) * LOOP_SECONDS / pulses;
    float pulse = smoothstep(0.0, 0.7, seconds) * exp(-max(seconds - 0.7, 0.0) * 0.85);
    return mix(0.35, pulse, moving_slower_than_frames(0.7)) * (1.0 - iLight);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
