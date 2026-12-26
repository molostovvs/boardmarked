layout(location = 0) out float across;
layout(location = 1) flat out vec4 stroke;

const float RADIUS_OF_DIAL = 1.985;

void main() {
    int degree = gl_InstanceIndex % 360;
    bool rim = gl_InstanceIndex >= 360;
    float length_of_tick = degree % 30 == 0 ? 0.066 : degree % 10 == 0 ? 0.048 : degree % 5 == 0 ? 0.034 : 0.020;
    float angle = TAU * float(degree) / 360.0;
    vec3 outward = vec3(cos(angle), sin(angle), 0.0);
    Camera c = camera();
    vec3 next_degree = vec3(cos(angle + DEGREE), sin(angle + DEGREE), 0.0);
    vec3 inner = seen(c, outward * RADIUS_OF_DIAL), outer = seen(c, rim ? next_degree * RADIUS_OF_DIAL : outward * (RADIUS_OF_DIAL + length_of_tick));
    gl_Position = NOWHERE;
    across = 0.0;
    stroke = vec4(0.0);
    if (min(inner.z, outer.z) < NEAR) return;
    vec2 a = projected(inner), b = projected(outer);
    vec2 sideways = normalize(vec2(a.y - b.y, b.x - a.x));
    float strength = 0.27 * smoothstep(NEAR, 0.9, inner.z) * mix(1.0, 0.45, smoothstep(2.0, 6.0, inner.z));
    stroke = light_or_ink(param_orbit_color * strength, param_orbit_color, 1.25 * strength);
    across = (float(gl_VertexIndex & 1) * 2.0 - 1.0) * 1.7;
    gl_Position = clip_from_screen(((gl_VertexIndex >> 1) == 0 ? a : b) + sideways * across * pixel_size());
}
