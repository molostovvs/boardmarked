layout(location = 0) out vec2 from_sun;
layout(location = 1) out vec3 direction;
layout(location = 2) flat out float sun_radius;

void main() {
    Camera c = camera();
    vec2 p = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0;
    gl_Position = vec4(p, 0.0, 1.0);
    from_sun = vec2(p.x * iResolution.x / iResolution.y, p.y) - sun_on_screen();
    direction = c.right * from_sun.x + c.up * from_sun.y + c.forward * FOCAL_LENGTH;
    sun_radius = FOCAL_LENGTH * SUN_RADIUS / length(c.eye);
}
