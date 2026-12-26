#include "swimming.glsl"

layout(location = 0) out vec2 place;

const int SEGMENTS = 14;
const float BLUR = 0.055;
const vec2 FALLS = vec2(0.075, -0.120);

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (iLight == 1.0) return;
    Pose pose = pose_now(gl_InstanceIndex);
    float along = float(gl_VertexIndex >> 1) / float(SEGMENTS), side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float s = mix(0.01, 1.0, along), above_bottom = 1.15 - depth_of(gl_InstanceIndex);
    Point p = point_at(pose, s);
    float half_width = half_width_at(s) + BLUR * (0.4 + above_bottom);
    place = vec2(along * 2.0 - 1.0, side);
    vec2 shadow = p.position + (leftwards(p.forward) * side * half_width) * pose.fish.body + FALLS * above_bottom;
    gl_Position = vec4(clip_from(shadow), 0.0, 1.0);
}
