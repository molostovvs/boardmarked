layout(location = 0) out vec2 from_center;
layout(location = 1) flat out float strength;

const float STARS_PER_AREA = 70.0, HALF_SIZE = 4.0;
const vec2 MARGIN = vec2(1.35, 1.25);

float bent_by(float off_axis) { return -0.77 * log(1.0 - CRITICAL_IMPACT / impact_at(off_axis)); }

float seen_at(float true_place) {
    const float CLOSEST = 1.02 * CRITICAL_IMPACT / VIEWER_DISTANCE, NUDGE = 1e-3;
    float seen = max(true_place, 2.0 * CLOSEST);
    for (int i = 0; i < 8; i++) {
        float bend = bent_by(seen), change = 1.0 - (bent_by(seen + NUDGE) - bend) / NUDGE;
        seen = max(seen - (seen - bend - true_place) / change, CLOSEST);
    }
    return seen;
}

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    vec2 extent = MARGIN * vec2(iResolution.x / iResolution.y, 1.0);
    if (float(gl_InstanceIndex) > STARS_PER_AREA * extent.x * extent.y * 4.0) return;
    uint a = hashed(uvec2(gl_InstanceIndex, 1)), b = hashed(uvec2(gl_InstanceIndex, 2));
    vec2 sky = (vec2(a >> 16, a & 65535u) / 32768.0 - 1.0) * extent;
    sky.x += 0.35 * sin(loop_angle());
    sky /= FOCAL_LENGTH * param_size;
    float true_place = length(sky), seen = seen_at(true_place);
    View v = view_through(sky * seen / true_place, disk_axis());
    float hidden = 0.0;
    for (int order = 0; order < 2; order++) {
        float radius = crossing(v, order, iChannel0).radius;
        if (radius < OUTER_EDGE) hidden += smooth_amount(radius);
    }
    strength = pow(float(b >> 8) / 16777216.0, 5.0) * exp(-6.0 * hidden);
    if (strength < 0.01) return;
    from_center = (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0) * HALF_SIZE;
    vec2 p = screen_from_plane(sky * seen / true_place) + from_center / 720.0;
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
