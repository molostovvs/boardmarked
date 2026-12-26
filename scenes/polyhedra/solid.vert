#include "solid.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 pairs_of_faces[PAIRS_OF_FACES];

void main() {
    mat3 view = object_to_camera();
    Solid solid = solid_now();
    for (int i = 0; i < PAIRS_OF_FACES; i++) pairs_of_faces[i] = vec4(view * face_normal(solid, i), face_distance(solid, i));
    place = (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0) * REACH;
    vec2 p = place + SOLID_PLACE;
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
