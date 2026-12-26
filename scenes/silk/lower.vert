#include "weave.glsl"

void main() {
    int in_layer = 2 * threads(), layer = gl_InstanceIndex / in_layer, pairs = threads() / 2;
    int place = gl_InstanceIndex % in_layer;
    if (layer > layers()) hide();
    else if (layer == layers()) draw_straight(place % threads(), place < threads());
    else draw_half(layer, place / pairs, place % pairs, LOWER_THREADS);
}
