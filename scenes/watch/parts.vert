layout(location = 0) out vec2 place;
layout(location = 1) flat out int part;
layout(location = 2) flat out float angle_at[MOMENTS];

float part_angle(float beats) {
    int arbor = ARBOR_OF_PART[part];
    if (part == LEVER_PART) return LINE_OF_ESCAPEMENT - PI / 2.0 + lever_angle(beats);
    if (part == BALANCE_PART) return LINE_OF_ESCAPEMENT + PI + balance_angle(beats);
    return phase(arbor) + turned(arbor, train_beats(beats));
}

void main() {
    part = gl_InstanceIndex;
    int arbor = ARBOR_OF_PART[part];
    vec2 center;
    float reach;
    if (part == LEVER_PART) {
        center = 0.5 * (PALLETS + BALANCE) - 0.1 * vec2(0.866, -0.5);
        reach = 0.78;
    } else if (part == BALANCE_PART) {
        center = BALANCE;
        reach = 1.12;
    } else {
        center = PLACE[arbor];
        reach = is_pinion(part) ? 0.5 * PINION_MODULE[arbor] * float(LEAVES[arbor] + 4) + 0.05
            : 0.5 * WHEEL_MODULE[arbor] * float(TEETH[arbor] + 4) + 0.10;
    }
    float between_moments = 0.0;
    if (part == ESCAPE_WHEEL_PART) between_moments = FRAMES_IN_A_BLUR * beats_in_a_frame() / float(MOMENTS);
    if (part == LEVER_PART) between_moments = blur_beats(FRAMES_IN_A_BLUR) / float(MOMENTS);
    if (part == BALANCE_PART) between_moments = blur_beats(FRAMES_IN_THE_BLUR_OF_THE_BALANCE) / float(MOMENTS - 1);
    for (int i = 0; i < MOMENTS; i++) angle_at[i] = part_angle(beats_now() - between_moments * float(i));
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    place = center + corner * reach;
    gl_Position = vec4(to_clip(place), 0.0, 1.0);
}
