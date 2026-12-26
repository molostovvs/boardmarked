#include "value.glsl"
#include "path.glsl"
layout(location = 0) out float columns_aside;
layout(location = 1) out float seconds_behind_front;
layout(location = 2) out float slant;
layout(location = 3) flat out uint waves_with_one;
layout(location = 4) flat out int is_carry;
layout(location = 5) flat out float reach;

void main() {
    int level = gl_InstanceIndex / (2 * BITS), bit = gl_InstanceIndex % BITS, span = 1 << level;
    bool carry = (gl_InstanceIndex / BITS) % 2 == 1;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (bit < (carry ? span : 2 * span)) return;
    waves_with_one = value_in_last_waves(bit - span, level, carry);
    bool invisible = !carry && waves_with_one == 0u;
    if (invisible) return;
    float along = place_along_of_vertex(gl_VertexIndex);
    Path path = path_between(x_of_bit(float(bit - span)), x_of_bit(float(bit)), level, along);
    columns_aside = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    seconds_behind_front = seconds_since_front(path.place);
    slant = path.slant;
    is_carry = int(carry);
    reach = reach_of_level(level);
    gl_Position = vec4((path.place.x + columns_aside * column_width()) / aspect(), path.place.y, 0.0, 1.0);
}
