const float TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const float HORIZON = 0.44, FOCAL_LENGTH = 1.5;
const float RING_SPEED = 0.075, SHORTEST_LIFE = 5.0, LONGEST_LIFE = 8.0;
const int LAMPS = 9;

struct Lamp { vec2 place; float light; };
struct Drop { vec2 center; float distance; float age; float life; float strength; vec4 chance; };

const Lamp LAMP[LAMPS] = Lamp[](
    Lamp(vec2(-3.05, 0.030), 0.45), Lamp(vec2(-1.62, 0.022), 0.55), Lamp(vec2(-1.47, 0.034), 0.30),
    Lamp(vec2(-0.46, 0.018), 0.22), Lamp(vec2(0.70, 0.026), 0.50), Lamp(vec2(0.98, 0.046), 1.00),
    Lamp(vec2(1.13, 0.024), 0.42), Lamp(vec2(2.02, 0.030), 0.60), Lamp(vec2(2.86, 0.022), 0.35));

float exposure_beyond_normal() { return max(iTimeDelta - 1.0 / 30.0, 0.0); }

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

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

float smooth_noise(float x, int row) {
    float f = fract(x);
    int column = int(floor(x));
    return mix(hash(ivec2(column, row)), hash(ivec2(column + 1, row)), f * f * (3.0 - 2.0 * f));
}

float smooth_noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + ivec2(1, 0)), f.x), mix(hash(cell + ivec2(0, 1)), hash(cell + ivec2(1, 1)), f.x), f.y);
}

float gust(float seconds, float x) {
    float t = TAU * seconds / LOOP_SECONDS;
    return 0.62 + 0.24 * sin(29.0 * t - 0.9 * x) + 0.14 * sin(67.0 * t - 1.7 * x + 2.0);
}

Drop drop_at(int instance) {
    vec4 slot = random(uvec2(instance, 977));
    float lives = floor(LOOP_SECONDS / mix(SHORTEST_LIFE, LONGEST_LIFE, slot.x));
    float progress = iTime / LOOP_SECONDS * lives + slot.y;
    int number = int(progress);
    vec4 chance = random(uvec2(instance, number % int(lives)));
    vec4 more = random(uvec2(instance + 7919, number % int(lives)));

    Drop d;
    d.life = LOOP_SECONDS / lives;
    d.age = fract(progress) * d.life;
    float below_horizon = 0.05 + 1.62 * pow(chance.y, 1.9);
    float x = (chance.x * 2.0 - 1.0) * (iResolution.x / iResolution.y + 0.15);
    d.center = vec2(x, HORIZON - below_horizon);
    d.distance = FOCAL_LENGTH / below_horizon;
    float falls = step(chance.z, gust(iTime - d.age, x));
    d.strength = falls * (0.35 + 0.65 * more.x * more.x);
    d.chance = more;
    return d;
}

vec4 to_clip(Drop d, vec3 from_center) {
    float z = d.distance + from_center.z;
    float x = d.center.x * z + from_center.x * FOCAL_LENGTH, y = HORIZON * z + (from_center.y - 1.0) * FOCAL_LENGTH;
    return vec4(x * iResolution.y / iResolution.x, y, 0.0, z);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
