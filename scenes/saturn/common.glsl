const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const float HORIZON = 0.42, FOCAL_LENGTH = 1.6;
const vec3 CAMERA = vec3(0.0, -2.47, 0.16);
const float LOOKS_LEFT_OF_PLANET = 0.38;
const vec2 FORWARD = vec2(-sin(LOOKS_LEFT_OF_PLANET), cos(LOOKS_LEFT_OF_PLANET));
const vec2 RIGHTWARD = vec2(FORWARD.y, -FORWARD.x);
const vec3 TO_SUN = normalize(vec3(0.95, -0.24, 0.25));

const float GAP = 2.214, GAP_HALF_WIDTH = 0.0115;
const float MOON_RADIUS = 0.0088, WAVE_LENGTH = 0.050, WAVES_REACH = 0.17;
const float FLOW_IN_LOOP = 24.0;

const int SIZES = 6;
const float SMALLEST_CELL = 0.0030, SIZE_STEP = 1.62, CELLS_IN_REACH = 98.0;
const float REACH_OF_SMALLEST = SMALLEST_CELL * CELLS_IN_REACH;

const vec3 PAPER = vec3(0.945, 0.920, 0.865);

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float noise(vec2 p, int rows) {
    ivec2 i = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    int row = (i.y + rows) % rows, next = (row + 1) % rows;
    return mix(mix(hash(ivec2(i.x, row)), hash(ivec2(i.x + 1, row)), f.x),
               mix(hash(ivec2(i.x, next)), hash(ivec2(i.x + 1, next)), f.x), f.y);
}

vec3 on_screen(vec3 world) {
    vec3 from_camera = world - CAMERA;
    float depth = dot(from_camera.xy, FORWARD);
    return vec3(dot(from_camera.xy, RIGHTWARD) * FOCAL_LENGTH, HORIZON * depth + from_camera.z * FOCAL_LENGTH, depth);
}

float moon_along() { return 0.17 + 0.10 * sin(2.0 * loop_angle()); }

float share_of_gap(float r, float along, float softness) {
    float behind_moon = along - moon_along();
    float wave = 0.50 * GAP_HALF_WIDTH * sin(TAU * behind_moon / WAVE_LENGTH) * exp(-abs(behind_moon) / WAVES_REACH) * smoothstep(0.0, 0.02, abs(behind_moon));
    float inner = GAP - GAP_HALF_WIDTH + (behind_moon > 0.0 ? wave : 0.0);
    float outer = GAP + GAP_HALF_WIDTH + (behind_moon < 0.0 ? wave : 0.0);
    return smoothstep(-softness, softness, r - inner) * smoothstep(-softness, softness, outer - r);
}

float clumps(float r, float along) {
    const int ROWS_PER_UNIT = 24;
    float row = (along + FLOW_IN_LOOP * iTime / LOOP_SECONDS) * float(ROWS_PER_UNIT);
    int rows = int(FLOW_IN_LOOP) * ROWS_PER_UNIT;
    return 0.45 + 0.70 * noise(vec2(r * 55.0, row), rows) + 0.40 * noise(vec2(r * 190.0, row * 3.0), rows * 3);
}

float sunlight_behind_planet(vec3 p) {
    float toward_sun = dot(p, TO_SUN);
    if (toward_sun > 0.0) return 1.0;
    return smoothstep(0.985, 1.02, length(p - toward_sun * TO_SUN));
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float line_at(float pixels_away, float width) { return clamp(0.5 * width + 0.5 - pixels_away, 0.0, min(width, 1.0)); }

float engraved(float x, float per_pixel, float pixels_apart, float darkness) {
    float level = -log2(per_pixel * pixels_apart), finer = fract(level), lines = x * exp2(floor(level));
    float pixels = pixels_apart * exp2(finer), from_middle = abs(fract(lines) - 0.5);
    float finer_width = darkness * pixels_apart * smoothstep(0.0, 1.0, finer), width = darkness * pixels - finer_width;
    return max(line_at((0.5 - from_middle) * pixels, width), line_at(from_middle * pixels, finer_width));
}

float hatched(vec2 pixel, float pixels_apart, float darkness) {
    float lines = (pixel.x + pixel.y) * 0.70711 / pixels_apart;
    return line_at((0.5 - abs(fract(lines) - 0.5)) * pixels_apart, darkness * pixels_apart);
}
