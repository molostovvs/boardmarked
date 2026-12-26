const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const int RISING_FISH = 5;
const float SECONDS_BETWEEN_RISES = 30.0, RING_SECONDS = 13.0, RISE_SECONDS = 5.0;

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float noise(vec2 p) {
    ivec2 i = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + ivec2(1, 0)), f.x), mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), f.x), f.y);
}

struct Fish {
    int number;
    float body;
    vec2 center, reach, wiggle, wiggle_start;
    float turned, start, start_y, rounds_y;
};

vec4 random(int number, int what) {
    return vec4(hash(ivec2(number, what)), hash(ivec2(number, what + 1)), hash(ivec2(number, what + 2)), hash(ivec2(number, what + 3)));
}

Fish fish_number(int number) {
    Fish f;
    vec4 a = random(number, 100), b = random(number, 200), c = random(number, 300);
    float day = TAU * iTime / LOOP_SECONDS;
    vec2 screen = vec2(max(iResolution.x, iResolution.y), min(iResolution.x, iResolution.y)) / iResolution.y;
    bool eight = number % 3 == 1;
    f.number = number;
    f.body = 0.50 * screen.y * param_size * mix(0.72, 1.12, a.x);
    f.reach = screen * (eight ? vec2(mix(0.75, 1.0, a.y), mix(0.55, 0.85, a.z)) : vec2(mix(0.38, 0.58, a.y), mix(0.76, 1.00, a.z)));
    f.center = screen * (vec2(b.x, b.y) - 0.5) * (eight ? vec2(0.30, 0.45) : vec2(1.0, 0.5));
    f.center += 0.12 * vec2(sin(3.0 * day + TAU * b.z), cos(4.0 * day + TAU * b.w));
    f.turned = 0.5 * (a.w - 0.5) + 0.12 * sin(5.0 * day + TAU * b.x);
    f.rounds_y = eight ? 2.0 : 1.0;
    f.start = TAU * c.x;
    f.start_y = (eight ? 0.0 : 0.25 * TAU) + 0.24 * (c.y - 0.5) + (c.w < 0.5 ? 0.0 : 0.5 * TAU);
    f.wiggle = 0.026 * vec2(1.0, 0.8);
    f.wiggle_start = TAU * vec2(c.z, b.z);
    return f;
}

vec2 turned(vec2 p, float angle) {
    float c = cos(angle), s = sin(angle);
    return vec2(c * p.x - s * p.y, s * p.x + c * p.y);
}

vec2 along_the_long_side(vec2 p) { return iResolution.x < iResolution.y ? p.yx : p; }

vec2 path(Fish f, float u) {
    vec2 p = f.reach * vec2(sin(u), sin(f.rounds_y * u + f.start_y)) + f.wiggle * sin(vec2(5.0, 4.0) * u + f.wiggle_start);
    return along_the_long_side(f.center + turned(p, f.turned));
}

vec2 path_velocity(Fish f, float u) {
    vec2 v = f.reach * vec2(cos(u), f.rounds_y * cos(f.rounds_y * u + f.start_y));
    return along_the_long_side(turned(v + f.wiggle * vec2(5.0, 4.0) * cos(vec2(5.0, 4.0) * u + f.wiggle_start), f.turned));
}

const float ROUND_SECONDS = 85.0;
const float PUSH_SHARE = 0.62;

struct Swim { float way; float speed; float effort; };

float pushes_per_loop(Fish f) { return floor(LOOP_SECONDS / mix(6.5, 10.0, hash(ivec2(f.number, 401)))); }
float rounds_per_loop(Fish f) { return floor(LOOP_SECONDS / ROUND_SECONDS * mix(0.85, 1.25, hash(ivec2(f.number, 402)))); }

Swim swim_at(Fish f, float seconds) {
    float day = TAU * seconds / LOOP_SECONDS;
    float pushes = pushes_per_loop(f), rounds = rounds_per_loop(f);
    float uneven = floor(pushes * 0.37), start = TAU * hash(ivec2(f.number, 403));
    float x = pushes * day + 0.9 * sin(uneven * day + 2.0 * start) + start;
    float x_speed = 1.0 + 0.9 * uneven / pushes * cos(uneven * day + 2.0 * start);
    vec3 sines = sin(x * vec3(1.0, 2.0, 3.0)), cosines = cos(x * vec3(1.0, 2.0, 3.0));
    float share = PUSH_SHARE * rounds / pushes;
    Swim s;
    s.way = rounds * day - share * dot(cosines, vec3(0.70, 0.20, 0.06)) + f.start;
    s.speed = 1.0 + PUSH_SHARE * x_speed * dot(sines, vec3(0.70, 0.40, 0.18));
    s.effort = smoothstep(-0.25, 1.0, dot(cosines, vec3(0.45, 0.35, 0.20))) * mix(0.55, 1.0, 0.5 + 0.5 * sin(uneven * day + start));
    return s;
}

struct Rise { float age; float since_nearest; float moment; };

Rise rise_of(int rising) {
    float rises = LOOP_SECONDS / SECONDS_BETWEEN_RISES;
    float progress = iTime / LOOP_SECONDS * rises + (float(rising) + 0.35 * hash(ivec2(rising, 501))) / float(RISING_FISH);
    Rise r;
    r.age = fract(progress) * SECONDS_BETWEEN_RISES;
    r.since_nearest = r.age > 0.5 * SECONDS_BETWEEN_RISES ? r.age - SECONDS_BETWEEN_RISES : r.age;
    r.moment = iTime - r.age;
    return r;
}

float depth_of(int number) {
    float rank = 1.0 - (float(number) + 0.5) / float(param_fish);
    float depth = 0.10 + 0.95 * rank;
    int rising = param_fish - 1 - number;
    if (rising < RISING_FISH) {
        float t = rise_of(rising).since_nearest / RISE_SECONDS;
        depth *= 1.0 - 0.9 * exp(-t * t);
    }
    return depth;
}

float light_pool(vec2 p) {
    float day = TAU * iTime / LOOP_SECONDS;
    vec2 drift = 1.6 * vec2(sin(3.0 * day), cos(2.0 * day));
    return 0.65 * noise(p * vec2(0.85, 1.2) + drift + 7.0) + 0.35 * noise(p * vec2(2.1, 2.9) - 1.4 * drift + 31.0);
}

vec2 clip_from(vec2 p) { return vec2(p.x * iResolution.y / iResolution.x, p.y); }

const vec3 DEEP_WATER = vec3(0.012, 0.024, 0.030), HIGH_WATER = vec3(0.058, 0.096, 0.101);
const vec3 PAPER = vec3(0.945, 0.925, 0.880), INK = vec3(0.090, 0.086, 0.088);

vec3 paper(vec2 pixel) {
    float grain = noise(pixel * vec2(0.55, 0.75)) - 0.5, fibre = noise(turned(pixel, 0.5) * vec2(0.035, 0.7)) - 0.5;
    float other = noise(turned(pixel, -0.9) * vec2(0.03, 0.6)) - 0.5;
    return PAPER * (1.0 + 0.022 * grain + 0.020 * fibre + 0.018 * other);
}

const float RING_SPEED = 0.052;

float ring_outer(float age) { return 0.03 + RING_SPEED * age; }
float ring_inner(float age) { return max(ring_outer(age) - 0.07 - 0.020 * age, 0.0); }

vec2 ring_center(int rising, Rise rise) {
    Fish f = fish_number(param_fish - 1 - rising);
    return path(f, swim_at(f, rise.moment).way);
}

const int PELVIC = 0, ANAL = 2, LOWER_TAIL = 3, UPPER_TAIL = 4, PECTORAL = 5, BODY = 7, DORSAL = 8, BARBEL = 9;
