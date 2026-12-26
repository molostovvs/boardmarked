const float TAU = 6.2831853;
const vec2 LAND = vec2(11.6, 3.4);
const float HIGHEST = 0.5, LARGEST_REACHED = 0.9;
const float PITCH = radians(50.0), FOCAL_LENGTH = 3.0;
const vec3 CAMERA = vec3(0.0, -0.80, 2.5), FORWARD = vec3(0.0, cos(PITCH), -sin(PITCH)), UP = vec3(0.0, sin(PITCH), cos(PITCH));
const float MIDDLE_DISTANCE = 3.2;
const vec3 MOON = normalize(vec3(-0.72, 0.38, 0.46));
const vec3 FIRST_LIGHT = vec3(1.0, 0.94, 0.82), FRESH_INK = vec3(0.74, 0.25, 0.14);
const int FLOODS = 8;
const float FLOOD_SECONDS = 80.0, FRONT_BEFORE_START = 0.055, FRONT_TRAVELS = 1.25;
const float GLOW_REACH = 22.0, TRAVELLERS_ON_THE_WAY = 140.0, SHARE_ON_THE_ROAD = 0.45;
const int TRAVELLERS_IN_A_LOOP = 336;

vec3 ground_at(vec2 p, float height) {
    vec3 ray = FORWARD * FOCAL_LENGTH + vec3(p.x, 0.0, 0.0) + UP * p.y;
    return CAMERA + ray * (height - CAMERA.z) / ray.z;
}

vec3 projected(vec3 place) {
    vec3 d = place - CAMERA;
    float away = dot(d, FORWARD);
    return vec3(FOCAL_LENGTH * vec2(d.x, dot(d, UP)) / away, away);
}

float pixels_of_1440() { return iResolution.y / 1440.0; }
vec2 clip_from_screen(vec2 p) { return p * vec2(iResolution.y / iResolution.x, 1.0); }
vec2 map_of(vec2 place) { return vec2(place.x / LAND.x + 0.5, place.y / LAND.y); }
float share_from_bytes(vec2 bytes) { return dot(bytes, vec2(65280.0, 255.0)) / 65535.0; }
float height_in(vec4 terrain) { return share_from_bytes(terrain.rg) * HIGHEST; }

int root_now() { return int(iTime / FLOOD_SECONDS) % FLOODS; }
int root_before() { return (root_now() + FLOODS - 1) % FLOODS; }

float front() {
    float gone = fract(iTime / FLOOD_SECONDS);
    return FRONT_TRAVELS * gone * gone - FRONT_BEFORE_START;
}

float distance_from_root(sampler2D distances, vec2 place, int root) {
    vec2 at = clamp(map_of(place), 0.002, 0.998);
    int pairs = FLOODS / 2;
    vec4 pair = textureLod(distances, vec2(at.x, (at.y + float(root / 2)) / float(pairs)), 0.0);
    return share_from_bytes(root % 2 == 0 ? pair.rg : pair.ba) / LARGEST_REACHED;
}

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float seed_of_traveller(int number) { return hash(ivec2(number, 11)); }
float seat_of_traveller(float seed) { return 0.3 + 0.4 * seed / SHARE_ON_THE_ROAD; }
float freshness_of_ink(float age) { return 1.0 - smoothstep(0.04, 0.19, age); }
