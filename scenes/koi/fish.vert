#include "swimming.glsl"

layout(location = 0) out vec4 place;
layout(location = 1) out float along_body;
layout(location = 2) flat out ivec2 part_and_fish;
layout(location = 3) flat out float depth;
layout(location = 4) out float leaning;

const int SEGMENTS = 32, VERTICES_PER_PART = 2 * (SEGMENTS + 1) + 2;
const float EDGE = 1.15;

struct Strip { vec2 center; vec2 across; float half_width; float along_body; float lean; };

Strip fin(Pose pose, float root, float side, float out_of_body, float angle, float trailing, float fin_length, float base, float spread, float q) {
    Point p = point_at(pose, root);
    vec2 left = leftwards(p.forward);
    float reach = fin_length * q, bent = angle - trailing * q * 0.5;
    vec2 direction = -p.forward * cos(bent) + left * side * sin(bent);
    float bent_here = angle - trailing * q;
    vec2 tangent = -p.forward * cos(bent_here) + left * side * sin(bent_here);
    Strip strip;
    strip.center = p.position + (left * side * out_of_body + direction * reach) * pose.fish.body;
    strip.across = vec2(-tangent.y, tangent.x) * side;
    strip.half_width = base + spread * pow(q, 0.70);
    strip.along_body = root;
    return strip;
}

Strip pectoral(Pose pose, float side, float q) {
    float t = TAU * iTime / LOOP_SECONDS;
    float effort = effort_at(pose, 0.9);
    float scull = sin(floor(LOOP_SECONDS / 5.3) * t + 2.1 * side + float(pose.fish.number));
    float angle = mix(1.13, 0.55, effort) + 0.13 * scull * (1.0 - effort) + 0.28 * side * pose.turn;
    float trailing = 0.45 + 0.20 * sin(floor(LOOP_SECONDS / 5.3) * t + 2.1 * side + float(pose.fish.number) - 1.2);
    return fin(pose, 0.205, side, 0.070, angle, trailing, 0.205, 0.014, 0.066, q);
}

Strip pelvic(Pose pose, float side, float q) {
    float angle = 0.42 + 0.10 * beat(pose, 0.4, 0.6) * side + 0.15 * side * pose.turn;
    return fin(pose, 0.47, side, 0.050, angle, 0.30, 0.125, 0.008, 0.036, q);
}

Strip anal(Pose pose, float q) {
    float lean = beat(pose, 0.7, 1.6) * effort_at(pose, 0.7);
    return fin(pose, 0.665, 1.0, 0.0, 0.42 * lean + 0.35 * pose.turn, 0.2 * lean, 0.115, 0.008, 0.020, q);
}

Strip tail(Pose pose, float side, float q) {
    float s = mix(0.775, 1.10, q);
    Point p = point_at(pose, s);
    float flow = beat(pose, s, 1.4) * effort_at(pose, s) + 0.5 * pose.turn;
    float opening = (0.024 * side + 0.044 * flow) * pow(q, 1.4);
    Strip strip;
    strip.center = p.position + leftwards(p.forward) * opening * pose.fish.body;
    strip.across = leftwards(normalize(p.forward - leftwards(p.forward) * 0.25 * opening / 0.1));
    strip.half_width = 0.013 + 0.044 * pow(q, 0.8);
    strip.along_body = s;
    return strip;
}

Strip dorsal(Pose pose, float q) {
    float s = mix(0.33, 0.74, q);
    Point p = point_at(pose, s);
    float lean = 0.75 * beat(pose, s, 1.5) * effort_at(pose, s) + 0.8 * pose.turn + 0.8 * (hash(ivec2(pose.fish.number, 610)) - 0.5);
    float height = 0.055 * smoothstep(0.0, 0.22, q) * (1.0 - 0.75 * smoothstep(0.2, 1.0, q)) * lean;
    Strip strip;
    strip.center = p.position + leftwards(p.forward) * 0.5 * height * pose.fish.body;
    strip.across = leftwards(p.forward);
    strip.lean = lean;
    strip.half_width = 0.5 * abs(height) + 0.0035 * smoothstep(0.0, 0.1, q) * smoothstep(1.0, 0.8, q);
    strip.along_body = s;
    return strip;
}

Strip barbel(Pose pose, float side, float q) {
    Strip strip = fin(pose, 0.022, side, 0.026, 1.75, 1.1, 0.055, 0.0, 0.0, q);
    strip.half_width = 0.0040 * (1.0 - 0.7 * q);
    return strip;
}

Strip body(Pose pose, float q) {
    float s = mix(-0.030, 0.83, pow(q, 1.35));
    Point p = point_at(pose, max(s, 0.0));
    Strip strip;
    strip.center = p.position + p.forward * max(-s, 0.0) * pose.fish.body;
    strip.across = leftwards(p.forward);
    strip.half_width = half_width_at(max(s, 0.0));
    strip.along_body = s;
    return strip;
}

Strip strip_of(Pose pose, int part, float q) {
    if (part < ANAL) return pelvic(pose, part == PELVIC ? 1.0 : -1.0, q);
    if (part == ANAL) return anal(pose, q);
    if (part <= UPPER_TAIL) return tail(pose, part == UPPER_TAIL ? 1.0 : -1.0, q);
    if (part < BODY) return pectoral(pose, part == PECTORAL ? 1.0 : -1.0, q);
    if (part == BODY) return body(pose, q);
    if (part == DORSAL) return dorsal(pose, q);
    return barbel(pose, part == BARBEL ? 1.0 : -1.0, q);
}

void main() {
    int number = gl_InstanceIndex, part = gl_VertexIndex / VERTICES_PER_PART;
    int corner = clamp(gl_VertexIndex % VERTICES_PER_PART - 1, 0, 2 * SEGMENTS + 1);
    float q = float(corner >> 1) / float(SEGMENTS), side = float(corner & 1) * 2.0 - 1.0;
    Pose pose = pose_now(number);
    Strip strip = strip_of(pose, part, q);
    depth = depth_of(number);
    float pixel = 2.0 / (iResolution.y * pose.fish.body);
    float reach = strip.half_width * EDGE + (2.0 + 6.0 * depth) * pixel;
    place = vec4(q, side * reach, strip.half_width, pixel);
    along_body = strip.along_body;
    part_and_fish = ivec2(part, number);
    leaning = part == DORSAL ? strip.lean : 0.0;
    gl_Position = vec4(clip_from(strip.center + strip.across * side * reach * pose.fish.body), 0.0, 1.0);
}
