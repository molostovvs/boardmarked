layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 ink;
layout(location = 2) flat out float sharpness;

const uvec2 EVEN_STEPS = uvec2(3242174889u, 2447445414u);
const float HALF_LENGTH = 1.65, HALF_WIDTH = 0.36, HALF_THICKNESS = 0.16;
const float FOCAL_LENGTH = 2.3, DISTANCE = 3.0;
const float LOWEST_FLIGHT = HORIZON + 0.07, WINGSPAN = 0.0120, WINGBEATS_PER_SECOND = 4.0, LEAST_PIXELS = 0.9;
const vec3 BIRD_AT_DUSK = vec3(0.012, 0.013, 0.018), BIRD_BY_DAY = vec3(0.115, 0.125, 0.150);

mat2 rotation(float angle) {
    float c = cos(angle), s = sin(angle);
    return mat2(c, s, -s, c);
}

vec3 place_in_slab(int bird, vec4 r) {
    vec2 even = vec2(uint(bird) * EVEN_STEPS) / 4294967296.0;
    float around = TAU * even.x, out_from_middle = sqrt(even.y);
    vec2 flat_place = out_from_middle * vec2(cos(around), sin(around));
    float stray = r.z * r.z * r.z * r.z * r.z * r.z * r.z * r.z;
    return vec3(flat_place + (r.xy - 0.5) * (0.02 + 0.10 * stray), (r.w * 2.0 - 1.0) * (1.0 + 0.6 * stray));
}

vec3 flock_center() {
    return vec3(iResolution.x / iResolution.y * (0.28 * sin(turns(23)) + 0.10 * sin(turns(41) + 1.0)),
                -0.10 + 0.09 * sin(turns(37) + 2.0) + 0.05 * sin(turns(61)),
                0.24 * sin(turns(29) + 0.6) + 0.10 * sin(turns(53)));
}

vec3 flight_direction(float x, vec3 deviation) {
    float turn_runs_through = 0.5 * x;
    vec3 of_the_flock = vec3(cos(turns(23) - turn_runs_through), 0.22 * cos(turns(37) - turn_runs_through + 2.0), 0.55);
    return normalize(of_the_flock + 0.5 * deviation);
}

float crowded(float x, float push) { return x + push * (1.0 - x * x); }

vec3 folded(vec3 m) {
    m.x += 0.075 * sin(5.6 * m.x + 2.4 * m.y - turns(263));
    m.y += 0.060 * sin(4.7 * m.y - 2.9 * m.x + turns(149));
    float along = crowded(m.x, 0.30 * sin(turns(47) + 1.0));
    float across = crowded(m.y, 0.55 * sin(1.6 * along - turns(67)));
    float width = 1.0 + 0.30 * sin(2.6 * along + turns(43) + 0.8) + 0.26 * sin(4.9 * along - turns(71));
    float thickness = 1.0 + 0.5 * sin(2.9 * along - turns(53) + 2.0);
    float length_now = HALF_LENGTH * (1.0 + 0.16 * sin(turns(31)) + 0.09 * sin(turns(67) + 1.0));
    float rounded = sqrt(max(1.0 - 0.85 * dot(m.xy, m.xy), 0.0));
    vec3 p = vec3(along * length_now, across * HALF_WIDTH * width, m.z * HALF_THICKNESS * thickness * rounded);

    float twist = 0.9 + 0.55 * sin(turns(19)) + 1.00 * sin(2.1 * along - turns(97)) + 0.45 * sin(3.3 * along + turns(43));
    p.yz = rotation(twist) * p.yz;
    p.y += 0.17 * sin(2.0 * along - turns(59) + 0.5) + 0.07 * sin(3.4 * along + turns(83));
    p.z += 0.22 * sin(1.7 * along + turns(47));

    p += vec3(0.16, 0.13, 0.16) * sin(2.1 * p.yzx + vec3(turns(73), turns(89) + 2.0, turns(61) + 4.0));
    p += 0.055 * sin(4.7 * p.zxy + vec3(turns(109) + 1.0, turns(127), turns(101) + 3.0));
    p.xz = rotation(0.40 * sin(turns(17)) + 0.25 * sin(turns(37))) * p.xz;
    return p;
}

vec2 above_the_marsh(vec2 place) {
    float height = place.y - LOWEST_FLIGHT;
    return vec2(place.x, LOWEST_FLIGHT + 0.5 * (height + sqrt(height * height + 0.09)));
}

float beats_that_frames_can_show() { return 1.0 - smoothstep(0.2, 0.5, WINGBEATS_PER_SECOND * iTimeDelta); }

void main() {
    vec4 r = random(uint(gl_InstanceIndex)), more = random(uint(gl_InstanceIndex) + 500000u);
    vec3 center = flock_center();
    vec3 p = folded(place_in_slab(gl_InstanceIndex, r)) + center;
    float to_screen = FOCAL_LENGTH / (DISTANCE + p.z);
    vec2 place = above_the_marsh(p.xy * to_screen);

    float beat = beats_that_frames_can_show() * sin(TAU * fract(iTime * WINGBEATS_PER_SECOND + more.x));
    vec3 flight = flight_direction(place.x, more.yzw - 0.5);
    float span = WINGSPAN * param_wingspan * to_screen * (0.80 + 0.3 * more.z);
    vec2 forward = normalize(flight.xy), aside = vec2(-forward.y, forward.x);
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 natural_size = vec2(0.34 * max(length(flight.xy), 0.4), 0.5 * (0.62 + 0.38 * beat)) * span;
    vec2 half_size = max(natural_size, vec2(LEAST_PIXELS * 2.0 / iResolution.y));
    float thinned = natural_size.x * natural_size.y / (half_size.x * half_size.y);
    vec2 at = place + (corner.x * half_size.x) * forward + (corner.y * half_size.y) * aside;

    sharpness = 0.5 * half_size.x * iResolution.y;
    float haze = clamp(0.20 + 0.32 * p.z, 0.0, 0.6);
    ink = vec4(mix(BIRD_AT_DUSK, BIRD_BY_DAY, iLight), (1.0 - haze) * thinned);
    gl_Position = vec4(at.x * iResolution.y / iResolution.x, at.y, 0.0, 1.0);
}
