layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 shine;

const float SHARE_IN_MILKY_WAY = 0.86;

vec3 star_direction(vec3 r, float thickness) {
    float height = r.x < SHARE_IN_MILKY_WAY ? thickness * sin(3.0 * (r.x / SHARE_IN_MILKY_WAY - 0.5)) : 2.0 * (r.x - SHARE_IN_MILKY_WAY) / (1.0 - SHARE_IN_MILKY_WAY) - 1.0;
    vec3 side = normalize(cross(GALACTIC_POLE, vec3(0.0, 0.0, 1.0))), front = cross(side, GALACTIC_POLE);
    return GALACTIC_POLE * height + sqrt(1.0 - height * height) * (side * cos(TAU * r.y) + front * sin(TAU * r.y));
}

void main() {
    vec3 r = random(uint(gl_InstanceIndex) + 9000u), s = random(uint(gl_InstanceIndex) + 70000u);
    vec3 view = seen_direction(camera(), star_direction(r, 0.03 + 0.26 * s.y * s.y));
    gl_Position = NOWHERE;
    corner = corner_of_quad(gl_VertexIndex);
    float strength = pow(r.z, r.x < SHARE_IN_MILKY_WAY ? 40.0 : 9.0);
    vec3 tint = mix(vec3(0.66, 0.72, 0.82), vec3(0.82, 0.76, 0.68), s.x);
    shine = light_or_ink(tint * (0.07 + 0.13 * s.z * s.z + 0.55 * strength), INK, 0.10 + 0.14 * s.z * s.z + 0.50 * strength);
    if (view.z < 0.2) return;
    float radius = (1.6 + 1.7 * strength) * line_scale() * pixel_size();
    gl_Position = clip_from_screen(projected(view) + corner * radius);
}
