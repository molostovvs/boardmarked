#include "thread.glsl"

void main() {
    int level = gl_InstanceIndex / (2 * BITS), bit = gl_InstanceIndex % BITS;
    bool carry = (gl_InstanceIndex / BITS) % 2 == 1;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (!carry && bit < (1 << level)) return;
    put_vertex(bit, bit, level, carry, float(gl_VertexIndex >> 1));
}
