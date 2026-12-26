layout(location = 0) out vec2 across;
layout(location = 1) flat out float softness;
layout(location = 2) flat out vec2 moved;

const float REACH = 2.2;

vec2 foot_of_shadow(vec3 p) {
    vec3 from_lamp = p - LAMP;
    return p.xz - from_lamp.xz * p.y / from_lamp.y;
}

void main() {
    int number = number_from_far(gl_InstanceIndex);
    vec3 p = ball(number, 0.5 * iTimeDelta), from_lamp = p - LAMP;
    vec2 along = normalize(from_lamp.xz), beside = vec2(-along.y, along.x);
    float stretch = length(from_lamp) / -from_lamp.y;
    softness = 0.35 + 0.35 * p.y;
    vec2 change = (foot_of_shadow(ball(number, 0.0)) - foot_of_shadow(ball(number, iTimeDelta))) / BALL;
    moved = vec2(dot(change, along) / stretch, dot(change, beside));
    across = (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0) * (REACH + 0.5 * abs(moved));
    vec2 at = foot_of_shadow(p) + BALL * (across.x * stretch * along + across.y * beside);
    gl_Position = projected(vec3(at.x, 0.0, at.y), camera());
}
