const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const float FOCAL_LENGTH = 3.7, AWAY = 2.8;
const vec2 MIDDLE_ON_SCREEN = vec2(0.16, 0.02);
const float ROLL = 0.33;
const float TURNS_OF_PATTERN = 1.0, ORBIT_SPEED = 0.0175, CORE_OF_ORBITS = 0.07;
const float ARMS = 2.0, WINDING = 2.75;
const float DISK_EDGE = 1.75;

const vec3 PLATE = vec3(0.905, 0.900, 0.872);
const vec3 SILVER = vec3(0.150, 0.150, 0.165);

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float noise(vec2 p, int seed) {
    ivec2 i = ivec2(floor(p)) + ivec2(seed * 517, seed * 131);
    vec2 f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(hash(i), hash(i + ivec2(1, 0)), f.x), mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), f.x), f.y);
}

float leaning(ivec2 corner, vec2 from_corner) {
    uvec2 q = uvec2(corner) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    n *= 2246822519u;
    vec2 slope = vec2(float(n >> 16), float(n & 65535u)) / 32768.0 - 1.0;
    return dot(slope, from_corner);
}

float smooth_noise(vec2 p, int seed) {
    ivec2 i = ivec2(floor(p)) + ivec2(seed * 517, seed * 131);
    vec2 f = fract(p), w = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(leaning(i, f), leaning(i + ivec2(1, 0), f - vec2(1.0, 0.0)), w.x),
               mix(leaning(i + ivec2(0, 1), f - vec2(0.0, 1.0)), leaning(i + ivec2(1, 1), f - 1.0), w.x), w.y);
}

mat2 rotation(float angle) {
    float c = cos(angle), s = sin(angle);
    return mat2(c, s, -s, c);
}

struct View { vec3 camera, right, up, forward; };

View view() {
    float a = loop_angle(), tilt = 1.06 + 0.07 * sin(2.0 * a), around = 0.10 * sin(3.0 * a + 1.0);
    vec3 forward = -vec3(sin(tilt) * sin(around), -sin(tilt) * cos(around), cos(tilt));
    vec3 right = vec3(cos(around), sin(around), 0.0), up = cross(right, forward);
    float away = AWAY * (1.0 + 0.04 * sin(2.0 * a + 0.7));
    mat2 roll = rotation(ROLL);
    return View(-forward * away, right * roll[0].x + up * roll[1].x, right * roll[0].y + up * roll[1].y, forward);
}

vec3 on_screen(View v, vec3 world) {
    vec3 d = world - v.camera;
    float depth = dot(d, v.forward);
    return vec3(vec2(dot(d, v.right), dot(d, v.up)) * FOCAL_LENGTH + MIDDLE_ON_SCREEN * depth, depth);
}

float smooth_arm_phase(vec2 in_pattern) {
    float bend = noise(in_pattern * 1.9 + 7.0, 3) - 0.5;
    return ARMS * (atan(in_pattern.y, in_pattern.x) + WINDING * log(length(in_pattern) + 0.02)) + 2.0 * bend;
}

float arm_phase(vec2 in_pattern) { return smooth_arm_phase(in_pattern) + 0.9 * (noise(in_pattern * 5.0 + 3.0, 4) - 0.5); }

float arms_at(float phase, float r) {
    float main_arms = exp(1.7 * (cos(phase) - 1.0)), spurs = exp(2.6 * (cos(2.0 * phase + 2.4 + 3.0 * r) - 1.0));
    return main_arms + 0.42 * spurs * smoothstep(0.35, 0.8, r);
}

vec2 foreground_place(int id) {
    float near = hash(ivec2(id, 21));
    vec2 place = vec2(hash(ivec2(id, 23)), hash(ivec2(id, 24))) * 2.0 - 1.0;
    return place * vec2(iResolution.x / iResolution.y, 1.0) * 1.1 + 0.10 * near * near * vec2(sin(3.0 * loop_angle()), sin(2.0 * loop_angle()));
}

float turn_of_pattern() { return TURNS_OF_PATTERN * loop_angle(); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
