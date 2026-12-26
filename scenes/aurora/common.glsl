const float TAU = 6.2831853, LOOP_SECONDS = 300.0;
const float HORIZON = -0.74, SHORE = HORIZON - 0.065, FOCAL_LENGTH = 1.3;
const float THICKNESS = 0.045;
const int CURTAINS = 3;

struct Curtain { float distance; float bend; float fold; float altitude; float ray_height; float light; float seed; };
struct Ray { vec2 foot; float height; float spacing; float edge_on_width; float light; };

const Curtain CURTAIN[CURTAINS] = Curtain[](
    Curtain(3.3, 0.75, 1.00, 1.60, 2.7, 1.00, 0.0),
    Curtain(6.2, 1.10, 0.85, 1.95, 2.8, 0.42, 37.0),
    Curtain(10.5, 0.80, 0.15, 0.55, 4.8, 0.27, 71.0));

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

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

float changing_noise(float place, float seconds_per_change, int row_seed) {
    int changes = int(round(LOOP_SECONDS / seconds_per_change));
    float moment = iTime / LOOP_SECONDS * float(changes);
    int column = int(floor(place)), row = int(moment);
    vec2 f = vec2(fract(place), fract(moment));
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    ivec2 now = ivec2(column, row % changes + row_seed), next = ivec2(column, (row + 1) % changes + row_seed);
    return mix(mix(hash(now), hash(now + ivec2(1, 0)), f.x), mix(hash(next), hash(next + ivec2(1, 0)), f.x), f.y);
}

vec2 curtain_from_above(Curtain c, float s) {
    float a = loop_angle(), p = s + c.seed;
    float wide = 1.15 * p + 2.0 * a + 0.8 * sin(0.43 * p - a), tight = 2.6 * p - 3.0 * a + 1.1 * sin(0.7 * p + 2.0 * a);
    float curl = c.fold * (0.5 + 0.5 * sin(0.61 * p + a + 1.0));
    float x = s + 0.55 * c.fold * sin(wide) + 0.42 * curl * sin(tight);
    float z = c.distance + c.bend * (0.55 * sin(0.37 * p - a) + 0.40 * cos(wide)) + 0.50 * curl * cos(tight);
    return vec2(x, z);
}

Ray ray_at(int instance, int rays_per_curtain) {
    Curtain c = CURTAIN[instance / rays_per_curtain];
    float aspect = iResolution.x / iResolution.y;
    float half_length = (aspect * (c.distance + c.bend) / FOCAL_LENGTH + c.fold) * 1.02;
    float step_length = 2.0 * half_length / float(rays_per_curtain);
    float s = (float(instance % rays_per_curtain) + 0.5) * step_length - half_length;
    vec2 place = curtain_from_above(c, s), beside = curtain_from_above(c, s + step_length);
    vec2 along = beside - place;
    float spacing = length(along);
    float p = s + c.seed, to_screen = FOCAL_LENGTH / place.y;

    float patches = smoothstep(0.22, 0.80, changing_noise(p * 0.45, 25.0, 1000));
    float broad = changing_noise(p * 3.0, 12.0, 2000);
    float fine = changing_noise(p * 11.0, 7.5, 3000);
    float finest = changing_noise(p * 31.0, 6.0, 4000);
    float streaks = 0.22 + 0.50 * broad * broad + 0.65 * broad * fine + 0.60 * fine * finest;

    Ray ray;
    ray.foot = vec2(place.x * to_screen, HORIZON + c.altitude * to_screen);
    ray.height = c.ray_height * to_screen * (0.55 + 0.30 * broad + 0.25 * fine) * (0.7 + 0.3 * patches);
    ray.spacing = spacing * to_screen;
    float edge_on = pow(abs(along.y) / spacing, 3.0);
    ray.edge_on_width = THICKNESS * c.distance * edge_on * to_screen;
    ray.light = c.light * streaks * (0.04 + patches) * (1.0 - 0.5 * edge_on);
    return ray;
}

float smooth_noise_2d(vec2 p, int layer) {
    vec2 f = fract(p);
    ivec2 cell = ivec2(floor(p)) + ivec2(0, layer);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + ivec2(1, 0)), f.x), mix(hash(cell + ivec2(0, 1)), hash(cell + ivec2(1, 1)), f.x), f.y);
}

vec2 mirrored_in_lake(vec2 p) { return vec2(p.x, SHORE + 1.7 * (SHORE - p.y)); }

vec2 leaning(vec2 p) { return vec2(p.x * (1.0 - 0.07 * (p.y - HORIZON)), p.y); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
