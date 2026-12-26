const float TAU = 6.2831853, LOOP_SECONDS = 900.0;
const int LAYERS = 4, TWIGS = 14, LEAVES = 9, BRANCHES = 28;
const int FIRST_BRANCH[LAYERS + 1] = int[](0, 2, 6, 14, 28);
const float SUN_RADIUS_ON_WALL[LAYERS] = float[](0.0095, 0.021, 0.044, 0.080);
const float DRIFT_WITH_THE_SUN[LAYERS] = float[](0.10, 0.22, 0.42, 0.70);
const float DESIGN_ASPECT = 2.39;

struct Branch { vec2 root; float angle; float reach; float bend; int layer; };
struct Curve { vec2 start; float angle; float bend; float reach; };

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float between(float low, float high, ivec2 seed) { return mix(low, high, hash(seed)); }

float aspect() { return iResolution.x / iResolution.y; }

float changing_noise(float seconds, float seconds_per_change, int row) {
    int changes = int(round(LOOP_SECONDS / seconds_per_change));
    float moment = fract(seconds / LOOP_SECONDS) * float(changes);
    int now = int(moment) % changes;
    float f = fract(moment);
    return mix(hash(ivec2(now, row)), hash(ivec2((now + 1) % changes, row)), f * f * (3.0 - 2.0 * f));
}

float gust(float x) {
    float seconds = iTime - 0.9 * x;
    float strength = smoothstep(0.30, 1.0, changing_noise(seconds, 14.0, 11));
    return param_wind * (0.14 + strength * (0.45 + 0.6 * changing_noise(seconds, 5.0, 12)));
}

float swing(float per_second, float phase) {
    float visible = 1.0 - smoothstep(0.12, 0.40, per_second * iTimeDelta);
    return visible * sin(TAU * (iTime / LOOP_SECONDS * round(per_second * LOOP_SECONDS) + phase));
}

vec2 direction(float angle) { return vec2(cos(angle), sin(angle)); }

float turn_towards_ground(float angle) { return -cos(angle); }

vec2 along(Curve c, float s) {
    float half_turn = 0.5 * c.bend * s;
    float chord = abs(half_turn) < 0.001 ? 1.0 : sin(half_turn) / half_turn;
    return c.start + c.reach * s * chord * direction(c.angle + half_turn);
}

vec2 drift_with_the_sun(int layer) {
    float a = TAU * iTime / LOOP_SECONDS;
    return DRIFT_WITH_THE_SUN[layer] * vec2(sin(a), 0.35 * sin(2.0 * a + 0.6));
}

int layer_of(int branch) {
    int layer = 0;
    for (int i = 1; i < LAYERS; i++) layer += branch >= FIRST_BRANCH[i] ? 1 : 0;
    return layer;
}

const vec4 PLACED[6] = vec4[](
    vec4(1.95, 1.18, 3.62, 1.75), vec4(-2.75, 0.62, 0.22, 1.25),
    vec4(0.35, 1.35, 3.75, 1.7), vec4(2.75, 0.35, 3.05, 1.4), vec4(-1.0, 1.4, 3.6, 1.5), vec4(2.6, 1.25, 3.5, 1.5));

Curve branch_curve(int branch, int layer) {
    ivec2 seed = ivec2(branch, 100);
    vec4 b;
    if (branch < 6) b = PLACED[branch];
    else {
        float side = hash(seed) < 0.7 ? 1.0 : -1.0;
        b = vec4(side * between(0.2, 2.9, seed + 1), between(0.55, 1.5, seed + 2), 0.0, between(1.0, 1.9, seed + 4));
        b.z = side > 0.0 ? between(3.1, 3.9, seed + 3) : between(-0.75, 0.05, seed + 3);
    }
    float sway = 0.035 * gust(b.x) * (0.7 + swing(between(0.09, 0.15, seed + 5), hash(seed + 6)));
    vec2 root = vec2(b.x * aspect() / DESIGN_ASPECT, b.y) + drift_with_the_sun(layer);
    return Curve(root, b.z + sway, turn_towards_ground(b.z) * between(0.25, 0.7, seed + 7) + 1.2 * sway, b.w);
}

Curve twig_curve(Curve branch, int id, int twig) {
    ivec2 seed = ivec2(id * TWIGS + twig, 200);
    float s = (float(twig) + 0.4 + 0.6 * hash(seed)) / float(TWIGS);
    vec2 start = along(branch, s);
    float branch_angle = branch.angle + branch.bend * s;
    float side = (twig & 1) == 0 ? 1.0 : -1.0;
    float angle = branch_angle + side * between(0.35, 0.95, seed + 1) * (1.0 - 0.7 * step(float(TWIGS) - 1.5, float(twig)));
    float reach = between(0.42, 0.80, seed + 2) * (1.15 - 0.55 * s);
    float droop = turn_towards_ground(angle) * between(0.5, 1.5, seed + 3);
    float wind = gust(start.x);
    float sway = wind * (0.08 + 0.07 * swing(between(0.12, 0.22, seed + 4), hash(seed + 5))
        + 0.02 * swing(between(0.35, 0.6, seed + 6), hash(seed + 7)));
    return Curve(start, angle + 0.4 * sway, droop + sway, reach);
}

vec4 only_in(int layer) { return vec4(layer == 0, layer == 1, layer == 2, layer == 3); }

vec4 on_screen(vec2 p) { return vec4(p.x / aspect(), p.y, 0.0, 1.0); }
