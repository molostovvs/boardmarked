#include "value.glsl"
#include "path.glsl"
layout(location = 0) out vec2 across_and_half_width;
layout(location = 1) out float seconds_behind_front;
layout(location = 2) out float slant;
layout(location = 3) flat out uint waves_with_one;
layout(location = 4) flat out int is_carry;
layout(location = 5) flat out float reach;
layout(location = 6) flat out float share_of_drawn_width;

const float HALF_WIDTH_OF_CARRY = 1.75, HALF_WIDTH_OF_PROPAGATE = 1.0;
const float WIDEST_PART_OF_COLUMN = 0.055;
const float APART = 0.20;

void put_vertex(int from_bit, int to_bit, int level, bool carry, float along) {
    bool straight = from_bit == to_bit;
    float unit = min(height_unit(), WIDEST_PART_OF_COLUMN * column_width() / pixel() / HALF_WIDTH_OF_CARRY);
    float true_half_width = (carry ? HALF_WIDTH_OF_CARRY : HALF_WIDTH_OF_PROPAGATE) * (straight ? 0.7 : 1.0) * param_thickness * unit;
    float half_width = max(true_half_width, carry ? 0.75 : 0.55);
    float aside = carry ? 0.0 : APART * column_width();
    float from = x_of_bit(float(from_bit)) + aside, to = x_of_bit(float(to_bit)) + aside;
    Path path = path_between(from, to, level, along);
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float extent = half_width + 1.0 + SHADOW * height_unit();
    seconds_behind_front = seconds_since_front(path.place);
    vec2 place = path.place + vec2(-path.tangent.y, path.tangent.x) * side * extent * pixel();
    across_and_half_width = vec2(side * extent, half_width);
    slant = path.slant;
    waves_with_one = value_in_last_waves(from_bit, level, carry);
    is_carry = int(carry);
    share_of_drawn_width = true_half_width / half_width;
    reach = reach_of_level(level);
    gl_Position = vec4(place.x / aspect(), place.y, 0.0, 1.0);
}
