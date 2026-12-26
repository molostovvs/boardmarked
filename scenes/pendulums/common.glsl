const float PI = 3.1415927, TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const float ROUND_SECONDS = 180.0;
const int FEWEST_SWINGS = 40;
const float GRAVITY = 24.0;
const float BALL = 0.40, REST_HEIGHT = 0.70;
const float ROW_AT_21_TO_9 = 23.0;
const float FOCAL_LENGTH = 3.4, CAMERA_DISTANCE = 19.8;
const float THREAD_WIDTH = 1.5;
const vec3 PAPER = vec3(0.952, 0.940, 0.912);
const vec3 LAMP = vec3(-7.0, 8.0, -12.5);
const vec2 LAMP_HALF_SIZE = vec2(7.0, 2.6);

struct Camera { vec3 place, right, up, forward; };

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }
float aspect() { return iResolution.x / iResolution.y; }
float row_length() { return ROW_AT_21_TO_9 * clamp(aspect() / 2.389, 0.7, 1.5); }

Camera camera() {
    float turn = radians(57.0 + 5.0 * sin(loop_angle())), pitch = radians(30.0 + 3.0 * sin(2.0 * loop_angle() + 1.0));
    vec3 ahead = vec3(cos(turn), 0.0, -sin(turn)), target = vec3(-0.7, 1.4, 0.0);
    Camera c;
    c.forward = ahead * cos(pitch) - vec3(0.0, sin(pitch), 0.0);
    c.right = vec3(sin(turn), 0.0, cos(turn));
    c.up = cross(c.right, c.forward);
    c.place = target - c.forward * CAMERA_DISTANCE;
    return c;
}

vec4 projected(vec3 p, Camera c) {
    vec3 from_camera = p - c.place;
    return vec4(dot(from_camera, c.right) * FOCAL_LENGTH / aspect(), dot(from_camera, c.up) * FOCAL_LENGTH, 0.0, dot(from_camera, c.forward));
}

float place_in_row(float number) { return (number / float(param_count - 1) - 0.5) * row_length(); }

float seconds_of_swing(float number) { return ROUND_SECONDS / (float(FEWEST_SWINGS) + number); }

vec3 ball_at_phase(float number, float turns) {
    float period = seconds_of_swing(number);
    float thread = GRAVITY * period * period / (TAU * TAU);
    float angle = asin(min(param_swing / thread, 0.9)) * cos(TAU * turns);
    return vec3(place_in_row(number), REST_HEIGHT + thread * (1.0 - cos(angle)), thread * sin(angle));
}

vec3 pivot(float number) {
    float period = seconds_of_swing(number);
    return vec3(place_in_row(number), REST_HEIGHT + GRAVITY * period * period / (TAU * TAU), 0.0);
}

float part_of_round(float seconds_ago) { return fract((iTime - seconds_ago) / ROUND_SECONDS + 1.0); }

float turns_of(int number, float seconds_ago) {
    return fract(part_of_round(seconds_ago) * float(FEWEST_SWINGS + number));
}

vec3 ball(int number, float seconds_ago) { return ball_at_phase(float(number), turns_of(number, seconds_ago)); }

int number_from_far(int instance) { return param_count - 1 - instance; }

vec3 light_on_floor(vec2 p) {
    vec2 from_pool = (p - vec2(-2.0, -2.5)) * vec2(0.075, 0.13);
    float pool = 1.0 / (1.0 + 2.2 * dot(from_pool, from_pool));
    return mix(vec3(0.0012), vec3(0.0190, 0.0172, 0.0150), pool * pool);
}

vec3 encoded(vec3 light) { return pow(1.0 - exp(-light), vec3(1.0 / 2.2)); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
