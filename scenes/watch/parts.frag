#include "surface.glsl"
layout(location = 1) flat in int part;
layout(location = 2) flat in float angle_at[MOMENTS];

const float ADDENDUM = 1.30, DEDENDUM = 1.57, TOOTH_WIDTH = 1.57;
const float LEAF_ADDENDUM = 0.67, LEAF_DEDENDUM = 1.75;
int moments_that_differ() {
    float turned = 0.0;
    for (int i = 1; i < MOMENTS; i++) turned = max(turned, abs(angle_at[i] - angle_at[0]));
    return turned > 0.5 * pixel ? MOMENTS : 1;
}

float toothed_edge(float r, float angle, int teeth, float module_size, float addendum, float dedendum, float tooth_width) {
    float pitch_radius = 0.5 * float(teeth) * module_size, half_width = 0.5 * tooth_width * module_size;
    float height = addendum * module_size;
    float x = abs(fold(angle, TAU / float(teeth))) * r, y = r - pitch_radius;
    float flank_radius = (height * height + half_width * half_width) / (2.0 * half_width);
    float tooth = y > 0.0 ? length(vec2(x + flank_radius - half_width, y)) - flank_radius : x - half_width * r / pitch_radius;
    return rounded_min(tooth, r - (pitch_radius - dedendum * module_size), 0.25 * module_size);
}

float spokes(float r, float angle, int arms, float hub, float rim, float half_width) {
    float to_arm = abs(fold(angle, TAU / float(arms)));
    float beside = to_arm < 0.5 * PI ? r * sin(to_arm) : r;
    float arm = beside - half_width * (1.25 - 0.45 * (r - hub) / (rim - hub));
    return -rounded_max(rounded_max(r - rim, hub - r, 0.0), -arm, 0.045);
}

Look wheel_look(int arbor) {
    vec3 brass = param_color * (arbor == CENTER ? 1.0 : 0.9);
    return arbor == ESCAPE ? Look(STEEL, STEEL_WASH) : Look(brass, BRASS_WASH);
}

vec4 train_wheel(int arbor) {
    vec2 p = place - PLACE[arbor];
    float r = length(p), angle = atan(p.y, p.x) - angle_at[0], module_size = WHEEL_MODULE[arbor];
    int teeth = TEETH[arbor], arms = arbor == CENTER ? 4 : 5;
    float pitch_radius = 0.5 * float(teeth) * module_size;
    float rim = pitch_radius * 0.845, hub = pitch_radius * 0.19;
    float d = toothed_edge(r, angle, teeth, module_size, ADDENDUM, DEDENDUM, TOOTH_WIDTH);
    d = max(d, spokes(r, angle, arms, hub, rim, 0.050));

    vec2 s = p - shadow_offset(0.05);
    float shadow_r = length(s), shadow_angle = atan(s.y, s.x) - angle_at[0];
    vec4 result = shadow(max(shadow_r - pitch_radius, spokes(shadow_r, shadow_angle, arms, hub, rim, 0.050)), 0.045, 0.75);
    put(result, painted(wheel_look(arbor), d, around(p), circular_grooves(r)));
    put_pitch_circle(result, p, pitch_radius);
    return result;
}

vec4 pinion(int arbor) {
    vec2 p = place - PLACE[arbor];
    float r = length(p), angle = atan(p.y, p.x) - angle_at[0], module_size = PINION_MODULE[arbor];
    int leaves = LEAVES[arbor];
    float width = arbor == CENTER ? 1.25 : 1.20;
    float d = toothed_edge(r, angle, leaves, module_size, LEAF_ADDENDUM, LEAF_DEDENDUM, width);
    float pitch_radius = 0.5 * float(leaves) * module_size;
    vec4 result = shadow(length(p - shadow_offset(0.03)) - pitch_radius, 0.03, 0.6);
    put(result, painted(Look(STEEL, STEEL_WASH), d, around(p), circular_grooves(r)));
    put(result, painted(Look(STEEL * 1.2, STEEL_WASH), r - 0.42 * pitch_radius, around(p), 1.0));
    return result;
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

vec4 escape_wheel() {
    vec2 p = place - PLACE[ESCAPE];
    float r = length(p), direction = atan(p.y, p.x);
    vec2 s = p - shadow_offset(0.04);
    vec4 result = shadow(max(length(s) - 0.80 * ESCAPE_RADIUS, 0.62 * ESCAPE_RADIUS - length(s)), 0.035, 0.7);
    if (r > 1.06 * ESCAPE_RADIUS) return result;
    float reflection = brushed(place, around(p)) * circular_grooves(r);
    int samples = moments_that_differ();
    vec4 wheel = vec4(0.0);
    for (int i = 0; i < samples; i++) {
        float angle = direction - angle_at[i];
        float d = max(escape_wheel_edge(p, r, angle), spokes(r, angle, 5, 0.13, 0.62 * ESCAPE_RADIUS, 0.026));
        Layer layer = painted_with(Look(STEEL, STEEL_WASH), d, slope(d), reflection);
        wheel += vec4(layer.color, 1.0) * layer.cover;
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
const float STONE_LENGTH = 0.36;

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
    float d = length(p) - 0.140;
    d = rounded_min(d, capsule(p, vec2(0.0), vec2(-0.50, 0.03), 0.075, 0.070), 0.10);
    d = rounded_min(d, capsule(p, vec2(0.0), vec2(0.68, -0.09), 0.075, 0.070), 0.10);
    d = rounded_min(d, min(holder(p, ENTRY), holder(p, EXIT)), 0.06);
    d = rounded_min(d, capsule(p, vec2(0.0), vec2(0.0, 1.22), 0.066, 0.038), 0.12);
    d = rounded_min(d, box(p - vec2(0.0, 1.345), vec2(0.125, 0.075)) - 0.03, 0.10);
    d = max(d, -box(p - vec2(0.0, REACH - JEWEL + 0.10), vec2(0.056, 0.165)));
    return max(d, 0.262 - length(p - vec2(0.0, REACH))) * ESCAPE_RADIUS;
}

vec4 lever_at(float angle, float reflection) {
    vec2 p = turn(place - PALLETS, -angle) / ESCAPE_RADIUS;
    float body = lever_body(p), stones = min(stone_edge(p, ENTRY), stone_edge(p, EXIT)) * ESCAPE_RADIUS;
    vec4 result = vec4(0.0);
    put(result, painted_with(Look(STEEL, STEEL_WASH), body, slope(body), reflection));
    put(result, painted_with(Look(param_jewels * 1.6, mix(PAPER, param_jewels, 0.55)), stones, slope(stones), reflection));
    return result;
}

vec4 lever() {
    float middle = 0.5 * (angle_at[0] + angle_at[MOMENTS - 1]);
    vec2 along = vec2(cos(middle), sin(middle)), from_pivot = place - PALLETS;
    float reflection = brushed(place, along);
    int samples = too_fast_to_follow() == 1.0 ? 2 : moments_that_differ();
    vec4 moving = vec4(0.0);
    for (int i = 0; i < samples; i++) moving += lever_at(angle_at[i], reflection);
    moving /= float(samples);
    vec4 result = shadow(lever_body(turn(from_pivot - shadow_offset(0.03), -middle) / ESCAPE_RADIUS), 0.025, 0.6);
    result = moving + result * (1.0 - moving.a);
    put(result, painted(Look(STEEL * 1.2, STEEL_WASH), length(from_pivot) - 0.0315, around(from_pivot), 1.0));
    return result;
}

float mainspring_coils(float r) { return r / 0.052 + (1.0 / 0.0235 - 1.0 / 0.052) * 0.03 * log(1.0 + exp((r - 0.90) / 0.03)); }

vec4 barrel() {
    vec2 p = place - PLACE[BARREL];
    float r = length(p), direction = atan(p.y, p.x), module_size = WHEEL_MODULE[BARREL];
    float d = toothed_edge(r, direction - angle_at[0], TEETH[BARREL], module_size, ADDENDUM, DEDENDUM, TOOTH_WIDTH);
    float wall = 1.235;
    vec4 result = shadow(length(p - shadow_offset(0.06)) - 0.5 * float(TEETH[BARREL]) * module_size, 0.05, 0.75);
    Look brass = Look(param_color, BRASS_WASH);
    put(result, painted(brass, max(d, wall - r), around(p), circular_grooves(r)));
    put_pitch_circle(result, p, 0.5 * float(TEETH[BARREL]) * module_size);
    if (r > wall) return result;
    float coil = mainspring_coils(r) - direction / TAU;
    float spacing = 0.002 / (mainspring_coils(r + 0.001) - mainspring_coils(r - 0.001));
    float beside = (fract(coil) - 0.5) * spacing;
    vec4 inner = vec4(mix(vec3(0.010), PAPER - 0.02, iLight), 1.0);
    bevel = 0.0025;
    put(inner, painted_with(Look(STEEL, STEEL_WASH), abs(beside) - 0.0070, p / r * sign(beside),
        brushed(place, around(p)) * circular_grooves(r)));
    inner.rgb *= 1.0 - mix(0.75, 0.10, iLight) * smoothstep(0.10, 0.0, wall - r);
    put(result, Layer(inner.rgb, inside(r - wall, pixel)));
    return result;
}

float share_of_period_before(float angle, float period, float half_width) {
    float x = angle / period + 0.5, whole = floor(x);
    return whole * 2.0 * half_width + clamp((x - whole - 0.5) * period + half_width, 0.0, 2.0 * half_width);
}

float swept(float r, float direction, float period, float widest) {
    float half_width = min(widest, 0.5 * period);
    float sum = 0.0, weights = 0.0, softness = min(max(pixel / r, 1.2 * too_fast_to_follow()), 0.5 * period);
    for (int i = 0; i < MOMENTS - 1; i++) {
        float weight = mix(float(min(i + 1, MOMENTS - 1 - i)), 1.0, too_fast_to_follow());
        weights += weight;
        float middle = 0.5 * (angle_at[i] + angle_at[i + 1]);
        float width = max(abs(angle_at[i + 1] - angle_at[i]), softness);
        sum += weight * (share_of_period_before(direction - middle + 0.5 * width, period, half_width)
            - share_of_period_before(direction - middle - 0.5 * width, period, half_width)) / width;
    }
    return sum / weights;
}

float half_angle(float r, float center_radius, float radius) {
    float x = radius * radius - (r - center_radius) * (r - center_radius);
    return x > 0.0 ? sqrt(x) / r : 0.0;
}

const float BALANCE_RADIUS = 0.90, BALANCE_RIM = 0.795, SCREWS = 18.0, ARM_PERIOD = TAU / 3.0;

float arm_half_angle(float r) {
    float flare = 0.030 * exp(-(r - 0.13) / 0.05) + 0.030 * exp(-(BALANCE_RIM - r) / 0.045);
    return asin(clamp((0.036 + flare) / r, 0.0, 1.0));
}

Layer swept_part(Look look, vec2 p, float direction, float period, float half_width) {
    float r = length(p), edge_width = mix(0.8 * BEVEL, 1.6 * pixel, iLight) / r;
    float whole = swept(r, direction, period, half_width);
    float flat_share = swept(r, direction, period, max(half_width - edge_width, 0.0)) / max(whole, 1e-3);
    float light = SURFACE_IN_THE_DARK + SURFACE_IN_THE_LIGHT * brushed(place, around(p)) * circular_grooves(r);
    vec3 metal = look.metal * param_contrast * mix(0.34, light, flat_share);
    return Layer(mix(metal, mix(param_color, look.wash, flat_share), iLight), whole);
}

vec4 balance() {
    vec2 p = place - BALANCE, s = p - shadow_offset(0.10);
    float r = length(p), direction = atan(p.y, p.x), shadow_r = length(s);
    Look brass = Look(param_color, BRASS_WASH), steel = Look(STEEL, STEEL_WASH);
    vec4 result = shadow(max(shadow_r - BALANCE_RADIUS, BALANCE_RIM - shadow_r), 0.05, 0.65);
    if (shadow_r < BALANCE_RIM) {
        float arm = swept(shadow_r, atan(s.y, s.x) + 0.5 * ARM_PERIOD, ARM_PERIOD, arm_half_angle(max(shadow_r, 0.05)) + 0.01);
        result = max(result, shadow(-1.0, 0.05, 0.55) * arm);
    }
    if (r > 0.08 && r < 0.200) {
        put(result, swept_part(steel, p, direction, TAU, radians(24.0)));
        float jewel = half_angle(r, IMPULSE_JEWEL_RADIUS, 0.025);
        if (jewel > 0.0) put(result, Layer(param_jewels * mix(0.7, 1.0, iLight), swept(r, direction, TAU, jewel)));
    }
    if (r > BALANCE_RADIUS - 0.01) {
        Layer screw = swept_part(brass, p, direction, TAU / SCREWS, 0.020 / r);
        screw.cover *= inside(r - BALANCE_RADIUS - 0.030, pixel);
        put(result, screw);
    }
    if (r > 0.10 && r < BALANCE_RIM + 0.01)
        put(result, swept_part(brass, p, direction + 0.5 * ARM_PERIOD, ARM_PERIOD, arm_half_angle(r)));
    put(result, painted(brass, min(max(r - BALANCE_RADIUS, BALANCE_RIM - r), r - 0.125), around(p), circular_grooves(r)));
    return result;
}

void main() {
    pixel = world_pixel();
    int arbor = ARBOR_OF_PART[part];
    if (part == ESCAPE_WHEEL_PART) color = escape_wheel();
    else if (part == LEVER_PART) color = lever();
    else if (part == BARREL_PART) color = barrel();
    else if (part == BALANCE_PART) color = balance();
    else if (is_pinion(part)) color = pinion(arbor);
    else color = train_wheel(arbor);
}
