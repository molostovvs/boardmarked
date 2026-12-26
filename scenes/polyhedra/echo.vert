#include "solid.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 pairs_of_faces[PAIRS_OF_FACES];

const vec2 ECHO_PLACE = vec2(0.78, -0.24);
const mat2 STRETCH = mat2(1.62, -0.22, -0.22, 1.36);

mat3 camera_to_lamp() {
    vec3 towards = normalize(LAMP), side = normalize(cross(vec3(0.0, 1.0, 0.0), towards));
    return transpose(mat3(side, cross(towards, side), towards));
}

void main() {
    mat3 view = camera_to_lamp() * object_to_camera();
    Solid solid = solid_now();
    for (int i = 0; i < PAIRS_OF_FACES; i++) pairs_of_faces[i] = vec4(view * face_normal(solid, i), face_distance(solid, i));
    place = (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0) * REACH;
    vec2 p = STRETCH * place + ECHO_PLACE;
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
