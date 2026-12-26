#include "moments.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) flat out vec3 lamp_now;
layout(location = 2) flat out int part;
layout(location = 3) flat out float angle_at[MOMENTS];

const vec2 CORNER[6] = vec2[](vec2(0.0), vec2(1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0));
const float ROOM = 0.10;

float angle_of_lever(float beats) { return LINE_OF_ESCAPEMENT - PI / 2.0 + lever_angle(beats); }

float angle_at_moment(int moment) {
    float beats = beats_before(FRAMES_IN_A_BLUR * float(moment) / float(MOMENTS - 1));
    if (part == ESCAPE_WHEEL) return angle_of_arbor(ESCAPE, beats);
    return mix(angle_of_lever(beats), angle_of_lever(float(moment & 1)), too_fast_to_follow());
}

void main() {
    part = gl_InstanceIndex;
    lamp_now = lamp();
    for (int i = 0; i < MOMENTS; i++) angle_at[i] = angle_at_moment(i);
    vec2 corner = CORNER[gl_VertexIndex % 6];
    if (part == ESCAPE_WHEEL) place = PLACE[ESCAPE] + (corner * 2.0 - 1.0) * 1.09 * ESCAPE_RADIUS;
    else {
        float middle = 0.5 * (angle_at[0] + angle_at[MOMENTS - 1]), swing = 0.5 * abs(angle_at[0] - angle_at[MOMENTS - 1]);
        vec2 pallets = vec2(ROOM + 0.5 * swing), fork = vec2(ROOM + 1.5 * swing, ROOM);
        vec2 p = gl_VertexIndex < 6 ? mix(vec2(-0.72, -0.42) - pallets, vec2(0.95, 0.30) + pallets, corner)
            : vec2(mix(-0.17 - fork.x, 0.17 + fork.x, corner.x), mix(0.30 + pallets.y, 1.46 + fork.y, corner.y));
        place = PALLETS + turn(p * ESCAPE_RADIUS, middle);
    }
    gl_Position = part == ESCAPE_WHEEL && gl_VertexIndex >= 6 ? vec4(0.0, 0.0, 0.0, 1.0) : on_screen(place);
}
