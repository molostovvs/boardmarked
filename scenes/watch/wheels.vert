#include "regions.glsl"
#include "moments.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) flat out vec3 lamp_now;
layout(location = 2) out vec2 from_arm;
layout(location = 3) out vec2 shadow_from_arm;
layout(location = 4) flat out Wheel wheel;

const int PARTS = 8;
const int ARBOR_OF_PART[PARTS] = int[](FOURTH, ESCAPE, THIRD, FOURTH, CENTER, THIRD, BARREL, CENTER);
const int SECTORS[PARTS] = int[](5, 1, 5, 1, 4, 1, 6, 1);
const int MOST_TEETH_IN_A_SECTOR = 20;

bool is_pinion(int part) { return (part & 1) == 1; }

vec2 from_center(float radius, float angle) { return radius * vec2(cos(angle), sin(angle)); }

vec2 shadow_offset(vec2 from, float height) { return height * (from - lamp_now.xy) * 0.6; }

float end_of_teeth_and_shadow(vec2 outward, float height_of_shadow) {
    const float SLACK = 0.02;
    float teeth = wheel.pitch_radius + ADDENDUM * wheel.module_size;
    vec2 offset = shadow_offset(wheel.center + outward * teeth, height_of_shadow);
    return max(teeth, wheel.pitch_radius + wheel.shadow_softness + dot(offset, outward)) + SLACK;
}

void draw(vec2 p, float direction_of_arm, float height_of_shadow) {
    place = wheel.center + p;
    from_arm = turn(p, -direction_of_arm);
    shadow_from_arm = turn(p - shadow_offset(place, height_of_shadow), -direction_of_arm);
    gl_Position = on_screen(place);
}

void draw_pinion(int arbor, float angle) {
    const vec2 CORNER[6] = vec2[](vec2(-1.0), vec2(1.0, -1.0), vec2(-1.0, 1.0), vec2(-1.0, 1.0), vec2(1.0, -1.0), vec2(1.0));
    if (gl_VertexIndex >= 6) return;
    wheel.region = PINION_REGION;
    wheel.arms = float(LEAVES[arbor]);
    wheel.module_size = PINION_MODULE[arbor];
    wheel.pitch_radius = 0.5 * wheel.arms * wheel.module_size;
    wheel.leaf_width = arbor == CENTER ? 1.25 : 1.20;
    wheel.shadow_softness = 0.03;
    draw(CORNER[gl_VertexIndex] * (wheel.pitch_radius + 2.0 * wheel.module_size + 0.05), angle, 0.03);
}

const int SIDE[6] = int[](0, 1, 0, 1, 1, 0);
const bool IS_OUTSIDE[6] = bool[](false, false, true, false, true, true);

void draw_sector(int arbor, int sector, int sectors, float angle) {
    int in_a_sector = TEETH[arbor] / sectors, triangle = gl_VertexIndex / 3, corner = gl_VertexIndex % 3;
    bool in_the_middle = triangle < MOST_TEETH_IN_A_SECTOR;
    int tooth = in_the_middle ? triangle : (triangle - MOST_TEETH_IN_A_SECTOR) / 2;
    if (tooth >= in_a_sector) return;
    wheel.arms = float(sectors);
    wheel.module_size = WHEEL_MODULE[arbor];
    wheel.pitch_radius = 0.5 * float(TEETH[arbor]) * wheel.module_size;
    wheel.brightness = arbor == CENTER || arbor == BARREL ? 1.0 : 0.9;
    wheel.shadow_softness = arbor == BARREL ? 0.05 : 0.045;
    wheel.region = !in_the_middle ? TEETH_REGION : arbor == BARREL ? MAINSPRING_REGION : ARMS_REGION;

    float tooth_angle = TAU / float(TEETH[arbor]), root = wheel.pitch_radius - DEDENDUM * wheel.module_size;
    float below_teeth = 0.5 * (root + (arbor == BARREL ? BARREL_WALL : RIM * wheel.pitch_radius));
    int number = (sector * in_a_sector + tooth - in_a_sector / 2 + TEETH[arbor]) % TEETH[arbor];
    int corner_of_quad = (gl_VertexIndex - 3 * MOST_TEETH_IN_A_SECTOR) % 6;
    int side = in_the_middle ? int(corner == 2) : SIDE[corner_of_quad];
    float direction = angle + (float((number + side) % TEETH[arbor]) - 0.5) * tooth_angle;
    float reference = angle + (in_the_middle ? float(sector * in_a_sector) : float(number)) * tooth_angle;
    float height_of_shadow = arbor == BARREL ? 0.06 : 0.05;
    float radius = in_the_middle && corner == 0 ? 0.0 : in_the_middle || !IS_OUTSIDE[corner_of_quad] ? below_teeth
        : end_of_teeth_and_shadow(from_center(1.0, direction), height_of_shadow);
    draw(from_center(radius, direction), reference, height_of_shadow);
}

void main() {
    int part = 0, sector = gl_InstanceIndex;
    while (part + 1 < PARTS && sector >= SECTORS[part]) sector -= SECTORS[part++];
    int arbor = ARBOR_OF_PART[part];
    float angle = angle_of_arbor(arbor, beats_now());
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    place = from_arm = shadow_from_arm = vec2(0.0);
    lamp_now = lamp();
    wheel = Wheel(PLACE[arbor], 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, ARMS_REGION);
    if (is_pinion(part)) draw_pinion(arbor, angle);
    else draw_sector(arbor, sector, SECTORS[part], angle);
}
