const int STEPS_ALONG_THE_PATH = 10;
const float WAVE_LENGTH = 0.95, BEAT_DISTANCE = 0.50, TAIL_SWING = 0.105, EFFORT_RUNS_DOWN_SECONDS = 1.1;
const float SHORTEST_STEP_OF_SLOW_BEAT = 0.10, LONGEST_STEP_OF_FAST_BEAT = 0.40, SLOW_BEAT = 0.55;
const float PATH_LENGTH = 9.0;
const float WIDTH[12] = float[](0.050, 0.071, 0.085, 0.095, 0.098, 0.094, 0.084, 0.069, 0.052, 0.036, 0.023, 0.016);
const float WIDTH_SPACING = 0.0727;

float half_width_at(float s) {
    float x = clamp(s / WIDTH_SPACING, 0.0, 10.999);
    int i = int(x);
    float f = x - float(i);
    float before = WIDTH[max(i - 1, 0)], from = WIDTH[i], to = WIDTH[i + 1], after = WIDTH[min(i + 2, 11)];
    float width = from + 0.5 * f * (to - before + f * (2.0 * before - 5.0 * from + 4.0 * to - after + f * (3.0 * (from - to) + after - before)));
    return width;
}

struct Pose { Fish fish; Swim swim; float beat_phase; float slow_beat_phase; float slow; float turn; };
struct Point { vec2 position; vec2 forward; };

Pose pose_now(int number) {
    Pose pose;
    pose.fish = fish_number(number);
    pose.swim = swim_at(pose.fish, iTime);
    float beats = round(PATH_LENGTH / (BEAT_DISTANCE * pose.fish.body));
    pose.beat_phase = beats * pose.swim.way;
    pose.slow_beat_phase = round(SLOW_BEAT * beats) * pose.swim.way;
    pose.slow = smoothstep(SHORTEST_STEP_OF_SLOW_BEAT, LONGEST_STEP_OF_FAST_BEAT, iTimeDelta);
    vec2 now = path_velocity(pose.fish, pose.swim.way);
    vec2 before = normalize(path_velocity(pose.fish, pose.swim.way - pose.fish.body / length(now)));
    now = normalize(now);
    pose.turn = before.x * now.y - before.y * now.x;
    return pose;
}

float effort_at(Pose pose, float s) {
    return swim_at(pose.fish, iTime - EFFORT_RUNS_DOWN_SECONDS * s).effort;
}

float swing_size(Pose pose, float s) {
    float behind_head = max(s - 0.12, 0.0) / 0.88;
    return TAIL_SWING * (0.035 + pow(behind_head, 1.9)) * (0.16 + 1.05 * effort_at(pose, s));
}

float beat(Pose pose, float s, float quarter) {
    float along = TAU * s / WAVE_LENGTH - quarter;
    return mix(sin(pose.beat_phase - along), sin(pose.slow_beat_phase - along), pose.slow);
}

float aside(Pose pose, float s) {
    float into_turn = 0.55 * pose.turn * (s - 0.35) * (s - 0.35) * smoothstep(0.1, 0.6, s);
    return swing_size(pose, s) * beat(pose, s, 0.0) + into_turn;
}

Point point_at(Pose pose, float s) {
    float u = pose.swim.way, step_length = s * pose.fish.body / float(STEPS_ALONG_THE_PATH);
    for (int i = 0; i < STEPS_ALONG_THE_PATH; i++) {
        float halfway = u - 0.5 * step_length / length(path_velocity(pose.fish, u));
        u -= step_length / length(path_velocity(pose.fish, halfway));
    }
    vec2 along = normalize(path_velocity(pose.fish, u)), left = vec2(-along.y, along.x);
    float here = aside(pose, s), behind = aside(pose, s + 0.02);
    Point p;
    p.position = path(pose.fish, u) + left * here * pose.fish.body;
    p.forward = normalize(along - left * (behind - here) / 0.02);
    return p;
}

vec2 leftwards(vec2 forward) { return vec2(-forward.y, forward.x); }
