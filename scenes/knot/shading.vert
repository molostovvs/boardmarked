#include "knot.glsl"
layout(location = 0) out float ink;

const float STRIPS_AROUND_TUBE = 40.0, PIECES_ALONG_TUBE = 360.0;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    ink = 0.0;
    if (iLight == 0.0) return;

    float s = float(gl_VertexIndex >> 1) / PIECES_ALONG_TUBE * TAU;
    float around_tube = float(gl_InstanceIndex + (gl_VertexIndex & 1)) / STRIPS_AROUND_TUBE * TAU;
    vec3 normal = normal_of_tube(s, around_tube), p = seen_by_camera(knot(s) + TUBE * normal);
    normal = seen_by_camera(normal);
    float shade = shade_on(normal), seen = smoothstep(0.0, 0.2, facing_camera(p, normal));
    if (seen > 0.0) {
        Cover cover = cover_by_other_parts(p);
        ink = iLight * seen * (1.0 - cover.hidden) * (0.02 + 0.19 * shade * shade + 0.17 * cover.shadow);
    }
    gl_Position = vec4(to_pixel(p) / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
