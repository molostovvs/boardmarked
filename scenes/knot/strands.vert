#include "knot.glsl"
layout(location = 0) out float pixels_from_middle;
layout(location = 1) out float light;
layout(location = 2) out float ink;
layout(location = 3) out float half_width;

const float PIECES_PER_STRAND = 900.0, HALF_STRIP_PIXELS = 2.0, GHOST_OF_HIDDEN_LINE = 0.035, STRANDS_OF_FULL_INK = 45.0;

float around_tube(float s) {
    return TAU * float(gl_InstanceIndex) / float(param_strands) + 3.0 * s + whole_turns(6.0);
}

vec3 strand(float s) {
    return seen_by_camera(knot(s) + TUBE * normal_of_tube(s, around_tube(s)));
}

void main() {
    float s = float(gl_VertexIndex >> 1) / PIECES_PER_STRAND * TAU;
    vec3 p = strand(s), normal = seen_by_camera(normal_of_tube(s, around_tube(s)));
    vec2 pixel = to_pixel(p), along = normalize(to_pixel(strand(s + 0.002)) - pixel);
    light = light_on(p, normal);
    ink = 0.0;
    half_width = 1.7;
    if (iLight > 0.0) {
        float shade = shade_on(normal), seen = smoothstep(-0.05, 0.15, facing_camera(p, normal)) * (1.0 - cover_by_other_parts(p).hidden);
        ink = iLight * mix(GHOST_OF_HIDDEN_LINE, 0.25 + 0.65 * shade, seen) * min(sqrt(STRANDS_OF_FULL_INK / float(param_strands)), 1.0);
        light = mix(light, ink, iLight);
        half_width = mix(half_width, 1.0 + 1.1 * shade * seen, iLight);
    }
    pixels_from_middle = (gl_VertexIndex & 1) == 0 ? -HALF_STRIP_PIXELS : HALF_STRIP_PIXELS;
    pixel += vec2(-along.y, along.x) * pixels_from_middle;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
