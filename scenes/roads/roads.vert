#include "network.glsl"
const int INSTANCES_OF_A_TREE = 210;

void main() {
    int from_last = (gl_InstanceIndex % INSTANCES_OF_A_TREE) * ROADS_OF_AN_INSTANCE + gl_VertexIndex / CORNERS;
    float fewest_travellers = mix(5.6, 3.0, param_small_roads);
    draw_road(gl_InstanceIndex >= INSTANCES_OF_A_TREE, INSTANCES_OF_A_TREE * ROADS_OF_AN_INSTANCE - 1 - from_last, Look(0.47, 1.2, 1.0, 0.4, fewest_travellers));
}
