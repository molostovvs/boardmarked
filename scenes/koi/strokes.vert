layout(location = 0) out vec3 around_and_across;
layout(location = 1) flat out vec3 tone_key_and_pixel;

const int SEGMENTS = 64, VERTICES_PER_RING = 2 * (SEGMENTS + 1) + 2;
const float HALF_WIDTH = 0.0065, THINNEST_IN_PIXELS = 2.4, GAP = 0.036;

void main() {
    int rising = gl_InstanceIndex, ring = gl_VertexIndex / VERTICES_PER_RING, corner = clamp(gl_VertexIndex % VERTICES_PER_RING - 1, 0, 2 * SEGMENTS + 1);
    Rise rise = rise_of(rising);
    float radius = ring_outer(rise.age) - 0.02 - (GAP + 0.0016 * rise.age) * float(ring) * (1.0 + 0.25 * float(ring));
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (iLight == 0.0 || rise.age > RING_SECONDS || rising >= param_fish || radius < 0.012) return;
    float angle = float(corner >> 1) / float(SEGMENTS) * TAU, side = float(corner & 1) * 2.0 - 1.0;
    vec2 outward = vec2(cos(angle), sin(angle));
    float pixel = 2.0 / iResolution.y, half_width = max(HALF_WIDTH, THINNEST_IN_PIXELS * pixel);
    float key = 7.0 * float(rising) + 3.0 * float(ring);
    radius *= 1.0 + 0.05 * (noise(1.3 * outward + key) - 0.5);
    float left = 1.0 - rise.age / RING_SECONDS;
    around_and_across = vec3(outward, side);
    tone_key_and_pixel = vec3(0.27 * HALF_WIDTH / half_width * left * smoothstep(0.012, 0.05, radius) * (1.0 - 0.22 * float(ring)), key, pixel / half_width);
    gl_Position = vec4(clip_from(ring_center(rising, rise) + outward * (radius + side * half_width)), 0.0, 1.0);
}
