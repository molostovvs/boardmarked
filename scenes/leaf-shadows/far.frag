#include "disk.glsl"

const int SAMPLES = 32;

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 to_uv = 0.5 * further_from_the_window((2.0 * uv.x - 1.0) * aspect()) * vec2(1.0 / aspect(), 1.0);
    vec2 shade = vec2(0.0);
    for (int i = 0; i < SAMPLES; i++) {
        vec2 offset = on_sun(i, SAMPLES) * to_uv;
        shade.x += textureLod(iChannel0, uv + SUN_RADIUS_ON_WALL[2] * offset, 1.5).b;
        shade.y += textureLod(iChannel0, uv + SUN_RADIUS_ON_WALL[3] * offset, 2.5).a;
    }
    fragColor = vec4(shade / float(SAMPLES), 0.0, 1.0);
}
