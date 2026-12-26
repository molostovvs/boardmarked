const float PI = 3.14159265, TAU = 6.2831853;
const float SECONDS_PER_BEAT = 1.2;
const int BEATS_PER_LOOP = 4500;

const int BARREL = 0, CENTER = 1, THIRD = 2, FOURTH = 3, ESCAPE = 4, ARBORS = 5;
const vec2 PLACE[ARBORS] = vec2[](vec2(-0.75000, -1.56821), vec2(-1.49364, -0.10874), vec2(-0.92500, 1.11070),
    vec2(0.15168, 1.35927), vec2(-0.10, 0.42));
const int TEETH[ARBORS] = int[](78, 80, 75, 80, 15);
const int LEAVES[ARBORS] = int[](0, 12, 10, 10, 8);
const float WHEEL_MODULE[ARBORS] = float[](0.0364, 0.0299, 0.0260, 0.0221, 0.0763);
const float PINION_MODULE[ARBORS] = float[](0.0, 0.0364, 0.0299, 0.0260, 0.0221);
const int BEATS_PER_TURN[ARBORS] = int[](117000, 18000, 2250, 300, 30);
const float DIRECTION[ARBORS] = float[](-1.0, 1.0, -1.0, 1.0, -1.0);
const float PLAY_IN_MODULES = 0.15;

const float LINE_OF_ESCAPEMENT = -PI / 6.0;
const float ESCAPE_RADIUS = 0.572;
const vec2 PALLETS = vec2(0.472, 0.08976), BALANCE = vec2(1.33803, -0.41024);
const float LEVER = 1.0, BANKING = radians(5.0), HALF_LIFT = radians(26.0), IMPULSE_JEWEL_RADIUS = 0.1692;
const float SWING = radians(215.0);
const float TOOTH_AT_ENTRY = radians(-0.2);

const vec2 VIEW_CENTER = vec2(0.25, 0.0);

float beats_now() { return iTime / SECONDS_PER_BEAT; }
float beats_in_a_frame() { return iTimeDelta / SECONDS_PER_BEAT; }

float too_fast_to_follow() { return smoothstep(0.12, 0.20, beats_in_a_frame()); }

float balance_angle(float beats) {
    int beat = int(floor(beats));
    return SWING * cos(PI * (beats - float(beat))) * ((beat & 1) == 0 ? -1.0 : 1.0);
}

const float HAIRSPRING_TURNS = 11.0, HAIRSPRING_INSIDE = 0.150, HAIRSPRING_OUTSIDE = 0.50, STUD_RADIUS = 0.575;
const float COCK = radians(38.0);

float lever_angle(float beats) {
    float balance = balance_angle(beats);
    if (abs(balance) > HALF_LIFT) return -sign(balance) * BANKING;
    return -atan(IMPULSE_JEWEL_RADIUS * sin(balance), LEVER - IMPULSE_JEWEL_RADIUS * cos(balance));
}

float between(float from, float to, float x) { return clamp((x - from) / (to - from), 0.0, 1.0); }

float escaped_degrees(float beats) {
    int beat = int(floor(beats));
    bool on_entry = (beat & 1) == 0;
    float way = 0.5 - 0.5 * lever_angle(beats) / BANKING * (on_entry ? 1.0 : -1.0);
    float recoil = -0.19 * between(0.0, 0.15, way);
    float on_stone = on_entry ? 2.90 * between(0.15, 0.40, way) + 3.11 * between(0.40, 0.70, way)
        : 2.32 * between(0.15, 0.40, way) + 3.69 * between(0.40, 0.70, way);
    float on_tooth = on_entry ? 3.72 * between(0.70, 0.95, way) : 4.19 * between(0.70, 0.90, way);
    float drop = on_entry ? 2.46 * between(0.95, 1.0, way) : 1.99 * between(0.90, 0.95, way);
    return recoil + on_stone + on_tooth + drop;
}

float train_beats(float beats) {
    float beat = floor(beats), inside = beats - beat;
    float even_flow = too_fast_to_follow();
    return beat + mix(escaped_degrees(beats) / 12.0, inside, even_flow);
}

float turned(int arbor, float train) {
    int whole = int(floor(train));
    int beat = whole % BEATS_PER_TURN[arbor];
    return DIRECTION[arbor] * TAU * (float(beat) + train - float(whole)) / float(BEATS_PER_TURN[arbor]);
}

float phase(int arbor) {
    float phase = LINE_OF_ESCAPEMENT - PI / 2.0 + TOOTH_AT_ENTRY;
    for (int driver = ESCAPE - 1; driver >= arbor; driver--) {
        int driven = driver + 1;
        vec2 to_driven = PLACE[driven] - PLACE[driver];
        float toward = atan(to_driven.y, to_driven.x), leaves = float(LEAVES[driven]);
        float gap = toward + PI + PI / leaves + DIRECTION[driver] * PLAY_IN_MODULES * 2.0 / leaves;
        phase = toward + (gap - phase) * leaves / float(TEETH[driver]);
    }
    return phase;
}

vec2 turn(vec2 p, float angle) {
    float c = cos(angle), s = sin(angle);
    return vec2(c * p.x - s * p.y, s * p.x + c * p.y);
}

float world_pixel() { return 2.0 / (iResolution.y * param_size); }
vec2 to_clip(vec2 world) {
    vec2 p = (world - VIEW_CENTER) * param_size + VIEW_CENTER;
    return vec2(p.x * iResolution.y / iResolution.x, p.y);
}
vec2 to_world(vec2 p) { return (p - VIEW_CENTER) / param_size + VIEW_CENTER; }

float hash(float n) {
    uint q = uint(int(n)) * 1597334673u;
    q = (q ^ (q >> 15)) * 2246822519u;
    q ^= q >> 13;
    return float(q >> 8) / 16777216.0;
}

float smooth_noise(float x) {
    float cell = floor(x), f = x - cell;
    return mix(hash(cell), hash(cell + 1.0), f * f * (3.0 - 2.0 * f));
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

vec3 lamp() {
    float t = TAU * iTime / (SECONDS_PER_BEAT * float(BEATS_PER_LOOP));
    return vec3(0.1 + 1.9 * sin(90.0 * t + 0.6), 0.75 + 0.75 * cos(144.0 * t), 1.0);
}

float glint(vec2 p, vec2 along, vec3 light, float sharpness) {
    vec3 half_way = normalize(light - vec3(p, 0.0)) + vec3(0.0, 0.0, 1.0);
    float with_grain = dot(half_way.xy, along), across = dot(half_way.xy, vec2(-along.y, along.x));
    return exp(-(with_grain * with_grain * sharpness + across * across * 2.0) / (half_way.z * half_way.z));
}

float glint_of_lamp(vec2 p, vec2 along) { return glint(p, along, lamp(), 42.0); }

float glint_of_window(vec2 p, vec2 along) {
    const vec3 WINDOW = vec3(-1.6, 2.4, 1.6);
    return 0.30 * glint(p, along, WINDOW, 12.0);
}

float brushed(vec2 p, vec2 along) { return glint_of_lamp(p, along) + glint_of_window(p, along); }

vec2 around(vec2 from_center) { return vec2(-from_center.y, from_center.x) / max(length(from_center), 1e-4); }

float inside(float distance, float softness) { return clamp(0.5 - distance / softness, 0.0, 1.0); }

float ink_line(float distance, float width_pixels) {
    float pixel = world_pixel(), width = width_pixels * iResolution.y / 1440.0;
    return clamp(0.5 * width + 0.5 - abs(distance) / pixel, 0.0, 1.0) * min(width, 1.0);
}

const float DASH_DOT_PERIOD = 0.070;

float dash_dot(float along) {
    float x = abs(fract(along / DASH_DOT_PERIOD) - 0.5) * DASH_DOT_PERIOD;
    return max(inside(0.0135 - x, world_pixel()), inside(x - 0.0025, world_pixel()));
}

const vec3 PAPER = vec3(0.957, 0.945, 0.918);

const int ESCAPE_WHEEL_PART = 0, LEVER_PART = 1, BARREL_PART = 8, CENTER_PINION_PART = 9, BALANCE_PART = 10, PARTS = 11;
const int ARBOR_OF_PART[PARTS] = int[](ESCAPE, -1, FOURTH, ESCAPE, THIRD, FOURTH, CENTER, THIRD, BARREL, CENTER, -1);
const int MOMENTS = 6;

bool is_pinion(int part) { return part >= 3 && (part & 1) == 1 && part <= CENTER_PINION_PART; }

const float FRAMES_IN_A_BLUR = 1.6, FRAMES_IN_THE_BLUR_OF_THE_BALANCE = 2.4;
