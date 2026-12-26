#include "surface.glsl"
layout(location = 1) in float pixels_across;
layout(location = 2) flat in float half_width_pixels;
layout(location = 3) in float share_of_time;

const vec3 BLUED_STEEL = vec3(0.56, 0.66, 0.84);

void main() {
    float cover = clamp(half_width_pixels + 0.5 - abs(pixels_across), 0.0, 1.0) * share_of_time;
    float light = (0.16 + 0.75 * brushed(place, around(place - BALANCE))) * param_contrast;
    color = vec4(mix(BLUED_STEEL * light, param_color, iLight), 1.0) * cover * mix(1.0, 0.85, iLight);
}
