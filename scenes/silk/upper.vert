#include "weave.glsl"

void main() {
    int in_layer = threads(), layer = gl_InstanceIndex / in_layer, pairs = threads() / 2;
    if (layer >= layers()) { hide(); return; }
    int place = gl_InstanceIndex % in_layer;
    draw_half(layer, place / pairs, place % pairs, UPPER_THREADS);
}
