#include "globe.glsl"
layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec3 light;

const float POINTS = 30000.0, GOLDEN_ANGLE = 2.3999632;
const vec3 SUN = vec3(-0.66, 0.48, 0.58);

vec3 point_on_spiral_from_pole_to_pole(float n) {
    return on_sphere(1.0 - 2.0 * n / POINTS, mod(n * GOLDEN_ANGLE, TAU));
}

float city_density(vec3 p) {
    return 0.38 - 0.3 * sin(9.0 * p.x + 4.0 * p.z) * sin(8.0 * p.y - 5.0 * p.z);
}

void main() {
    vec3 p = point_on_spiral_from_pole_to_pole(float(gl_InstanceIndex) + 0.5), seen = seen_by_camera(p);
    vec3 r = random(uint(gl_InstanceIndex));
    float height = height_above_sea(p), coast = smoothstep(0.35, 0.0, height);
    float day = smoothstep(-0.2, 0.8, dot(seen, SUN)), rim = 1.0 - max(dot(seen, to_camera(seen)), 0.0);
    bool land = height > 0.0, city = land && r.x * r.x > 1.0 - city_density(p);

    float land_light = mix(0.12, 0.8 + 0.7 * coast, day), sea_light = mix(0.04, 0.16, day) + 0.3 * rim * rim * day;
    light = param_color * (land ? land_light : sea_light);
    if (city) light += param_arc_color * (0.3 + 0.7 * r.y) * (1.0 - day);
    light *= mix(0.02, 1.0, on_the_visible_side(seen));

    float radius_pixels = (land ? 2.5 : 1.9) * iResolution.y / 1440.0 + 0.6;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    gl_Position = vec4((to_pixel(seen) + corner * radius_pixels) / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
