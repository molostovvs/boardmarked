#include "surface.glsl"
#include "moments.glsl"
layout(location = 2) flat in int part;
layout(location = 3) flat in float angle_at[MOMENTS];

const float NOT_YET = -1.0, OPAQUE_ENOUGH = 0.87;

int moments_that_differ() {
    float turned = 0.0;
    for (int i = 1; i < MOMENTS; i++) turned = max(turned, abs(angle_at[i] - angle_at[0]));
    return turned > 0.5 * pixel ? MOMENTS : 1;
}


float polygon(vec2 p, vec2 corners[8]) {
    float d = 1e3, side = 1.0;
    for (int i = 0, j = 7; i < 8; j = i, i++) {
        vec2 edge = corners[j] - corners[i], w = p - corners[i];
        vec2 b = w - edge * clamp(dot(w, edge) / dot(edge, edge), 0.0, 1.0);
        d = min(d, dot(b, b));
        bvec3 c = bvec3(p.y >= corners[i].y, p.y < corners[j].y, edge.x * w.y > edge.y * w.x);
        if (all(c) || all(not(c))) side = -side;
    }
    return side * sqrt(d);
}

const vec2 CLUB_TOOTH[8] = vec2[](vec2(1.0, 0.0), vec2(1.0215, 0.0804), vec2(0.975, 0.091), vec2(0.900, 0.100),
    vec2(0.830, 0.140), vec2(0.720, 0.235), vec2(0.720, 0.110), vec2(0.835, 0.0735));

float escape_wheel_edge(vec2 p, float r, float angle) {
    const float TOOTH = TAU / 15.0;
    float turned_back = fold(angle - 0.35 * TOOTH, TOOTH) + 0.35 * TOOTH;
    float scaled = r / ESCAPE_RADIUS;
    float tooth = scaled > 0.70 ? polygon(scaled * vec2(cos(turned_back), sin(turned_back)), CLUB_TOOTH) : 1.0;
    return min(tooth, scaled - 0.775) * ESCAPE_RADIUS;
}

float escape_wheel_spokes(float r, float angle) {
    float to_arm = abs(fold(angle, TAU / 5.0));
    return spokes(r, r * sin(min(to_arm, 0.5 * PI)), 0.13, 0.62 * ESCAPE_RADIUS, 0.026);
}

vec4 escape_wheel() {
    vec2 p = place - PLACE[ESCAPE], s = p - shadow_offset(0.04);
    float r = length(p), direction = atan(p.y, p.x), shadow_r = length(s);
    vec4 result = shadow(max(shadow_r - 0.80 * ESCAPE_RADIUS, 0.62 * ESCAPE_RADIUS - shadow_r), 0.035, 0.7);
    if (r > 1.06 * ESCAPE_RADIUS) return result;
    float reflection = NOT_YET;
    int samples = moments_that_differ();
    vec4 wheel = vec4(0.0);
    for (int i = 0; i < samples; i++) {
        float angle = direction - angle_at[i];
        float d = max(escape_wheel_edge(p, r, angle), escape_wheel_spokes(r, angle));
        vec2 outward = slope(d);
        if (is_outside(d)) continue;
        if (reflection == NOT_YET) reflection = brushed(place, around(p)) * circular_grooves(r);
        wheel += alone(painted_with(STEEL_LOOK, d, outward, reflection));
    }
    wheel /= float(samples);
    return wheel + result * (1.0 - wheel.a);
}

float capsule(vec2 p, vec2 from, vec2 to, float from_width, float to_width) {
    vec2 along = to - from;
    float t = clamp(dot(p - from, along) / dot(along, along), 0.0, 1.0);
    return length(p - from - along * t) - mix(from_width, to_width, t);
}

float box(vec2 p, vec2 half_size) {
    vec2 q = abs(p) - half_size;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
}

struct Stone { vec2 locking_corner; vec2 releasing_corner; vec2 outward; };

const Stone ENTRY = Stone(vec2(-0.51669, -0.25761), vec2(-0.39807, -0.25520), vec2(-0.22495, 0.97437));
const Stone EXIT = Stone(vec2(0.51669, -0.25761), vec2(0.57536, -0.36599), vec2(0.60182, 0.79864));
const float STONE_LENGTH = 0.36, ONLY_THE_SHAFT = 0.50;

Stone nearer_stone(vec2 p) { return p.x < 0.0 ? ENTRY : EXIT; }

float stone_edge(vec2 p, Stone stone) {
    vec2 side = vec2(stone.outward.y, -stone.outward.x), q = p - stone.locking_corner;
    vec2 impulse = stone.releasing_corner - stone.locking_corner;
    float across = dot(q, side), width = dot(impulse, side), depth = dot(q, stone.outward);
    float face = (dot(impulse, stone.outward) * across / width - depth) * width / length(impulse);
    return max(max(-across, across - width), max(face, depth - STONE_LENGTH));
}

float holder(vec2 p, Stone stone) {
    vec2 side = vec2(stone.outward.y, -stone.outward.x);
    vec2 q = p - 0.5 * (stone.locking_corner + stone.releasing_corner) - 0.285 * stone.outward;
    return box(vec2(dot(q, side), dot(q, stone.outward)), vec2(0.085, 0.085)) - 0.025;
}

float lever_body(vec2 p) {
    const float REACH = LEVER / ESCAPE_RADIUS, JEWEL = IMPULSE_JEWEL_RADIUS / ESCAPE_RADIUS;
    if (p.y > ONLY_THE_SHAFT) {
        float shaft = rounded_min(capsule(p, vec2(0.0), vec2(0.0, 1.22), 0.066, 0.038), box(p - vec2(0.0, 1.345), vec2(0.125, 0.075)) - 0.03, 0.10);
        shaft = max(shaft, -box(p - vec2(0.0, REACH - JEWEL + 0.10), vec2(0.056, 0.165)));
        return max(shaft, 0.262 - length(p - vec2(0.0, REACH))) * ESCAPE_RADIUS;
    }
    float d = length(p) - 0.140;
    d = rounded_min(d, capsule(p, vec2(0.0), vec2(-0.50, 0.03), 0.075, 0.070), 0.10);
    d = rounded_min(d, capsule(p, vec2(0.0), vec2(0.68, -0.09), 0.075, 0.070), 0.10);
    d = rounded_min(d, holder(p, nearer_stone(p)), 0.06);
    return rounded_min(d, capsule(p, vec2(0.0), vec2(0.0, 1.22), 0.066, 0.038), 0.12) * ESCAPE_RADIUS;
}

vec4 lever_at(float angle, vec2 along, inout float reflection) {
    vec2 p = turn(place - PALLETS, -angle) / ESCAPE_RADIUS;
    float body = lever_body(p), stones = stone_edge(p, nearer_stone(p)) * ESCAPE_RADIUS;
    vec2 outward = slope(body), outward_of_stones = slope(stones);
    vec4 result = vec4(0.0);
    if (is_outside(min(body, stones))) return result;
    if (reflection == NOT_YET) reflection = brushed(place, along);
    put(result, painted_with(STEEL_LOOK, body, outward, reflection));
    put(result, painted_with(Look(param_jewels * 1.6, mix(PAPER, param_jewels, 0.55)), stones, outward_of_stones, reflection));
    return result;
}

vec4 lever() {
    float middle = 0.5 * (angle_at[0] + angle_at[MOMENTS - 1]);
    vec2 along = vec2(cos(middle), sin(middle)), from_pivot = place - PALLETS;
    float reflection = NOT_YET;
    int samples = too_fast_to_follow() == 1.0 ? 2 : moments_that_differ();
    vec4 moving = vec4(0.0);
    for (int i = 0; i < samples; i++) moving += lever_at(angle_at[i], along, reflection);
    moving /= float(samples);
    vec4 result = moving;
    if (moving.a < OPAQUE_ENOUGH) result += shadow(lever_body(turn(from_pivot - shadow_offset(0.03), -middle) / ESCAPE_RADIUS), 0.025, 0.6) * (1.0 - moving.a);
    put(result, painted(Look(STEEL * 1.2, STEEL_WASH), length(from_pivot) - 0.0315, around(from_pivot), 1.0));
    return result;
}

void main() {
    pixel = world_pixel();
    color = part == ESCAPE_WHEEL ? escape_wheel() : lever();
}
