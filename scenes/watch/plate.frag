#include "polish.glsl"
const vec3 STEEL = vec3(0.62, 0.67, 0.74);

vec3 metal_plate(vec2 p, Polish polish) {
    float sunk = inside(recess(p), world_pixel());
    float glint = mix(glint_of_lamp(p, polish.around_spot), glint_of_lamp(p, GROOVES_OF_RECESS), sunk);
    return STEEL * (polish.steady_light + polish.lamplight * glint) * param_contrast;
}

vec3 drawing_paper(vec2 p) {
    float d = recess(p);
    float ink = ink_line(d, 1.1) * 0.55;
    return mix(PAPER, param_color, ink * param_contrast);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = to_world((2.0 * fragCoord - iResolution.xy) / iResolution.y);
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color += (1.0 - iLight) * metal_plate(p, unpacked(texelFetch(iChannel0, ivec2(fragCoord), 0)));
    if (iLight > 0.0) color += iLight * drawing_paper(p);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
