layout(location = 0) out vec2 outward;
layout(location = 1) flat out float age;

void main() {
    int rising = gl_InstanceIndex;
    Rise rise = rise_of(rising);
    age = rise.age;
    if (rise.age > RING_SECONDS || rising >= param_fish) { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec2 middle = ring_center(rising, rise);
    float angle = float(gl_VertexIndex >> 1) / 64.0 * TAU;
    float radius = (gl_VertexIndex & 1) == 0 ? ring_inner(age) : ring_outer(age) * 1.002;
    outward = radius * vec2(cos(angle), sin(angle));
    gl_Position = vec4(clip_from(middle + outward), 0.0, 1.0);
}
