#include "land_vertex.glsl"

void main() { draw_instance(FIELDS * SLOTS + FIRST_TREE + gl_InstanceIndex); }
