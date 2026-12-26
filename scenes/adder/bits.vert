#include "value.glsl"
layout(location = 0) out vec2 from_center;
layout(location = 1) flat out float seconds_behind_front;
layout(location = 2) flat out uint waves_with_one;
layout(location = 3) flat out float radius;

const int FIRST_NUMBER = 0, SECOND_NUMBER = 1, SUM = 2, CELLS = 3;

void main() {
    int row = gl_InstanceIndex / BITS, bit = gl_InstanceIndex % BITS;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    float y = row == FIRST_NUMBER ? TOP + 0.070 : row == SECOND_NUMBER ? TOP + 0.035 : row == SUM ? BOTTOM - 0.035 : y_of_level(row - CELLS + 1);
    if (row >= CELLS && bit < (1 << (row - CELLS))) return;
    vec2 place = vec2(x_of_bit(float(bit)), y);
    waves_with_one = 0u;
    for (int wave = 0; wave < WAVES; wave++) {
        int step = step_before(wave);
        uvec2 number = row == SUM ? sum_of(step) : row >= CELLS ? addition_after(step, row - CELLS + 1).generate
            : row == FIRST_NUMBER ? addition_of_step(step).a : addition_of_step(step).b;
        if (bit_of(number, bit)) waves_with_one |= 1u << wave;
    }
    seconds_behind_front = seconds_since_front(place);
    radius = (row >= CELLS ? 3.4 : 5.0) * height_unit() * sqrt(param_thickness);
    radius = min(radius, (row >= CELLS ? 0.15 : 0.25) * column_width() / pixel());
    from_center = (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0) * (radius + 1.0);
    place += from_center * pixel();
    gl_Position = vec4(place.x / aspect(), place.y, 0.0, 1.0);
}
