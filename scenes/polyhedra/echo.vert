#include "tiles.glsl"

const vec2 ECHO_PLACE = vec2(0.78, -0.24);
const mat2 STRETCH = mat2(1.62, -0.22, -0.22, 1.36);

mat3 camera_to_lamp() {
    vec3 towards = normalize(LAMP), side = normalize(cross(vec3(0.0, 1.0, 0.0), towards));
    return transpose(mat3(side, cross(towards, side), towards));
}

void main() {
    bool visible = choose_faces(camera_to_lamp() * object_to_camera());
    vec2 p = STRETCH * place + ECHO_PLACE;
    gl_Position = visible ? vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}
