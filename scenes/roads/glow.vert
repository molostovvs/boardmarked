#include "network.glsl"
const int INSTANCES_OF_A_TREE = 30;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (iLight == 1.0) return;
    int record = (gl_InstanceIndex % INSTANCES_OF_A_TREE) * ROADS_OF_AN_INSTANCE + gl_VertexIndex / CORNERS;
    draw_road(gl_InstanceIndex >= INSTANCES_OF_A_TREE, record, Look(0.6, 0.5, GLOW_REACH * pixels_of_1440(), 0.0, 5.6));
}
