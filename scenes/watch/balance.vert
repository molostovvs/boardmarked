#include "moments.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) flat out vec3 lamp_now;
layout(location = 2) flat out float middle_of_swing;
layout(location = 3) flat out float half_swing;
layout(location = 4) flat out float angle_at[MOMENTS];
layout(location = 10) flat out vec2 middle_of_arm[3];

float angle_of_balance(float beats) { return LINE_OF_ESCAPEMENT + PI + balance_angle(beats); }

void main() {
    float least = 1e9, most = -1e9;
    for (int i = 0; i < MOMENTS; i++) {
        float share = float(i) / float(MOMENTS - 1);
        angle_at[i] = mix(angle_of_balance(beats_before(FRAMES_IN_THE_BLUR_OF_THE_BALANCE * share)), angle_of_balance(share), too_fast_to_follow());
        least = min(least, angle_at[i]);
        most = max(most, angle_at[i]);
    }
    middle_of_swing = 0.5 * (least + most);
    half_swing = 0.5 * (most - least);
    for (int i = 0; i < 3; i++) middle_of_arm[i] = turn(vec2(1.0, 0.0), middle_of_swing + (float(i) + 0.5) * TAU / 3.0);
    lamp_now = lamp();
    place = BALANCE + 1.12 * (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0);
    gl_Position = on_screen(place);
}
