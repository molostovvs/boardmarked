#include "towns.glsl"

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (iLight == 1.0) return;
    vec2 center = center_of_town(gl_InstanceIndex);
    float light = (0.30 + 1.10 * size_of_town(gl_InstanceIndex)) * (0.55 + 0.9 * just_reached(center));
    place_light(center, 75.0, vec4(param_color * light, 0.0));
}
