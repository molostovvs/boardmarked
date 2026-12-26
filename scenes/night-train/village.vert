#include "land_vertex.glsl"

void main() { draw_instance(FIELDS * SLOTS + FIRST_GLOW + gl_InstanceIndex); }
