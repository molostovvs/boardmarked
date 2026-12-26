layout(location = 0) out float across;
layout(location = 1) out vec4 stroke;
layout(location = 2) flat out float half_width_in_pixels;

const int PIECES = 720;

void main() {
    int planet = gl_InstanceIndex + 1;
    Orbit o = ORBIT[gl_InstanceIndex];
    float behind = float(gl_VertexIndex >> 1) / float(PIECES);
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float eccentric = planet_anomaly(planet) - TAU * behind;
    Camera c = camera();
    vec3 here = seen(c, on_orbit(o, eccentric)), next = seen(c, on_orbit(o, eccentric - 0.004));
    float nearness = clamp(2.2 / max(here.z, 0.3), 0.35, 3.0);
    half_width_in_pixels = 0.0;
    float width = (0.62 + 0.34 * nearness) * line_scale();
    float trail = 0.17 + 0.68 * pow(1.0 - behind, 4.0);
    trail *= mix(1.0, 0.45, smoothstep(3.0, 9.0, here.z)) * smoothstep(NEAR, 0.6, here.z);
    stroke = light_or_ink(param_orbit_color * trail * 0.80, param_orbit_color, min(trail * 1.15, 1.0));
    across = side * (width + 1.0);
    half_width_in_pixels = width;
    gl_Position = NOWHERE;
    if (here.z < NEAR || next.z < NEAR) {
        stroke = vec4(0.0);
        here.z = NEAR;
        next = here + vec3(0.01, 0.0, 0.0);
    }
    vec2 p = projected(here), along = projected(next) - p;
    vec2 sideways = normalize(vec2(-along.y, along.x) + vec2(1e-7, 0.0));
    gl_Position = clip_from_screen(p + sideways * across * pixel_size());
}
