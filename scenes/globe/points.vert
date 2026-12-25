#include "globe.glsl"
// One instance is one point. A spiral from pole to pole spreads them evenly. The land shines by day; at night only its
// cities do.
layout(location = 0) out vec2 corner;         // -1 to 1
layout(location = 1) flat out vec3 light;

const float COUNT = 30000.0;                  // instances in scene.toml
const float GOLDEN_ANGLE = 2.3999632;
const vec3 SUN = vec3(-0.66, 0.48, 0.58);

void main() {
    float n = float(gl_InstanceIndex) + 0.5, y = 1.0 - 2.0 * n / COUNT, a = mod(n * GOLDEN_ANGLE, TAU);
    vec3 p = vec3(sqrt(1.0 - y * y) * vec2(cos(a), sin(a)), y).xzy, seen = view(p), r = random(uint(gl_InstanceIndex));

    float height = land(p), coast = smoothstep(0.35, 0.0, height), day = smoothstep(-0.2, 0.8, dot(seen, SUN));
    bool city = height > 0.0 && r.x * r.x > 0.62 + 0.3 * sin(9.0 * p.x + 4.0 * p.z) * sin(8.0 * p.y - 5.0 * p.z);
    float limb = 1.0 - max(dot(seen, normalize(vec3(0.0, 0.0, DISTANCE) - seen)), 0.0);
    light = param_color * (height > 0.0 ? mix(0.12, 0.8 + 0.7 * coast, day) : mix(0.04, 0.16, day) + 0.3 * limb * limb * day);
    if (city) light += param_arc_color * (0.3 + 0.7 * r.y) * (1.0 - day);
    light *= mix(0.02, 1.0, in_front(seen));

    float radius = (height > 0.0 ? 2.5 : 1.9) * iResolution.y / 1440.0 + 0.6;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    gl_Position = vec4((to_pixel(seen) + corner * radius) / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
