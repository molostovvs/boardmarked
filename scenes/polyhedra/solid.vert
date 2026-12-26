#include "tiles.glsl"

void main() {
    bool visible = choose_faces(object_to_camera());
    vec2 p = place + SOLID_PLACE;
    gl_Position = visible ? vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}
