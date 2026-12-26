layout(location = 0) out float across;
layout(location = 1) out vec3 light;

const float TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const int RINGS = 3, SEGMENTS = 96, VERTICES_PER_RING = 2 * (SEGMENTS + 1) + 2;
const float CAMERA_PITCH = 0.66, FOCAL_LENGTH = 2.6;
const float SHORTEST_LIFE = 8.0, LONGEST_LIFE = 17.0;
const float RING_SPEED = 0.024, SHORTEST_GAP_SECONDS = 0.8, LONGEST_GAP_SECONDS = 1.9;
const float LINE_RADIUS = 2.4, THINNEST_LINE_RADIUS = 1.3;

vec4 random(uvec2 seed) {
    uvec4 v = uvec4(seed, seed.x * 3u + 11u, seed.y * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzxy * v.wxyz;
        v ^= v >> 16u;
    }
    return vec4(v) / 4294967296.0;
}

float depth_of(vec2 water) {
    return sin(CAMERA_PITCH) + water.y * cos(CAMERA_PITCH);
}

vec2 water_to_screen(vec2 water) {
    return FOCAL_LENGTH * vec2(water.x, water.y * sin(CAMERA_PITCH) - cos(CAMERA_PITCH)) / depth_of(water);
}

float distance_on_water(float screen_y) {
    float up = screen_y / FOCAL_LENGTH;
    return (cos(CAMERA_PITCH) + up * sin(CAMERA_PITCH)) / (sin(CAMERA_PITCH) - up * cos(CAMERA_PITCH));
}

void main() {
    vec4 slot = random(uvec2(gl_InstanceIndex, 977));
    float drops_per_loop = floor(LOOP_SECONDS / mix(SHORTEST_LIFE, LONGEST_LIFE, slot.x));
    float progress = iTime / LOOP_SECONDS * drops_per_loop + slot.y;
    float life = LOOP_SECONDS / drops_per_loop, age = fract(progress) * life;
    vec4 drop = random(uvec2(gl_InstanceIndex, int(progress) % int(drops_per_loop)));

    float aspect = iResolution.x / iResolution.y;
    vec2 landing = vec2((drop.x * 2.0 - 1.0) * (aspect + 0.1), mix(-1.15, 1.1, pow(drop.y, 0.8)));
    vec2 center = vec2(0.0, distance_on_water(landing.y));

    int ring = gl_VertexIndex / VERTICES_PER_RING;
    int corner = clamp(gl_VertexIndex % VERTICES_PER_RING - 1, 0, VERTICES_PER_RING - 3);
    float angle = float(corner >> 1) / float(SEGMENTS) * TAU;
    vec2 outward = vec2(cos(angle), sin(angle));
    float delay = float(ring) * mix(SHORTEST_GAP_SECONDS, LONGEST_GAP_SECONDS, drop.w) * (1.0 + 0.12 * float(ring));
    float ring_age = max(age - delay, 0.0), ring_life = life - delay;
    vec2 water = center + outward * (RING_SPEED * ring_age + 0.001);

    float half_height = 0.5 * iResolution.y;
    vec2 screen = water_to_screen(water);
    vec2 along = normalize(water_to_screen(water + vec2(-outward.y, outward.x) * 0.001) - screen);
    float wanted_radius = LINE_RADIUS * iResolution.y / 1440.0 * 1.6 / depth_of(water);
    float line_radius = max(wanted_radius, THINNEST_LINE_RADIUS);
    across = float(corner & 1) * 2.0 - 1.0;
    vec2 pixel = (screen + vec2(landing.x, 0.0)) * half_height + vec2(along.y, -along.x) * across * line_radius;
    gl_Position = vec4(pixel / (0.5 * iResolution.xy), 0.0, 1.0);

    float left = 1.0 - ring_age / ring_life;
    float fade = smoothstep(0.0, 1.2, ring_age) * left * sqrt(left);
    float strength = (0.35 + 0.65 * drop.z * drop.z) * (1.0 - 0.28 * float(ring));
    float tilt = outward.y > 0.0 ? 0.75 : 1.0;
    float catches_sky = 0.22 + 0.78 * tilt * outward.y * outward.y;
    light = param_color * param_brightness * fade * strength * catches_sky * wanted_radius / line_radius;
}
