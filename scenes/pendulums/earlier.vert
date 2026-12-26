layout(location = 0) out vec2 local;
layout(location = 1) flat out float ink;

const float SECONDS_BETWEEN = 0.16;
const vec2 CORNERS[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));

void main() {
    int steps_ago = 4 - gl_VertexIndex / 6;
    ink = iLight * param_traces * 0.42 * (1.0 - 0.21 * float(steps_ago));
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    local = CORNERS[gl_VertexIndex % 6] * 1.1;
    if (ink <= 0.0) return;
    Camera c = camera();
    vec3 at = ball(number_from_far(gl_InstanceIndex), float(steps_ago) * SECONDS_BETWEEN);
    gl_Position = projected(at + BALL * (local.x * c.right + local.y * c.up), c);
}
