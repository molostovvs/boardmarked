#include "thread.glsl"

void main() {
    int level = gl_InstanceIndex / (2 * BITS), bit = gl_InstanceIndex % BITS, span = 1 << level;
    bool carry = (gl_InstanceIndex / BITS) % 2 == 1;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (bit < (carry ? span : 2 * span)) return;
    put_vertex(bit - span, bit, level, carry, place_along_of_vertex(gl_VertexIndex));
}
