layout(location = 0) out vec2 place;
layout(location = 1) flat out int part;
layout(location = 2) flat out float angle_at[MOMENTS];

float part_angle(float beats) {
    int arbor = ARBOR_OF_PART[part];
    if (part == LEVER_PART) return LINE_OF_ESCAPEMENT - PI / 2.0 + lever_angle(beats);
    if (part == BALANCE_PART) return LINE_OF_ESCAPEMENT + PI + balance_angle(beats);
    return phase(arbor) + turned(arbor, train_beats(beats));
}

float angle_at_moment(int moment) {
    float share = float(moment) / float(MOMENTS - 1), frame = beats_in_a_frame();
    if (part == ESCAPE_WHEEL_PART) return part_angle(beats_now() - FRAMES_IN_A_BLUR * frame * share);
    if (part == LEVER_PART)
        return mix(part_angle(beats_now() - FRAMES_IN_A_BLUR * frame * share), part_angle(float(moment & 1)), too_fast_to_follow());
    if (part == BALANCE_PART)
        return mix(part_angle(beats_now() - FRAMES_IN_THE_BLUR_OF_THE_BALANCE * frame * share), part_angle(share), too_fast_to_follow());
    return part_angle(beats_now());
}

void main() {
    part = gl_InstanceIndex;
    int arbor = ARBOR_OF_PART[part];
    vec2 center, half_size;
    float leaning = 0.0;
    if (part == LEVER_PART) {
        center = PALLETS + turn(vec2(0.295, 0.0), LINE_OF_ESCAPEMENT);
        half_size = vec2(0.60, 0.56);
        leaning = LINE_OF_ESCAPEMENT;
    } else if (part == BALANCE_PART) {
        center = BALANCE;
        half_size = vec2(1.12);
    } else {
        center = PLACE[arbor];
        half_size = vec2(is_pinion(part) ? 0.5 * PINION_MODULE[arbor] * float(LEAVES[arbor] + 4) + 0.05
            : 0.5 * WHEEL_MODULE[arbor] * float(TEETH[arbor] + 4) + 0.10);
    }
    for (int i = 0; i < MOMENTS; i++) angle_at[i] = angle_at_moment(i);
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    place = center + turn(corner * half_size, leaning);
    gl_Position = vec4(to_clip(place), 0.0, 1.0);
}
