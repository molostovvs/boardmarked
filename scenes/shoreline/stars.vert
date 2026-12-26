#include "field.glsl"
layout(location = 0) out vec2 pixels;
layout(location = 1) flat out vec3 strength;

const float HALO = 26.0, SMALLEST_UNIT = 0.45;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    Star s = star_at(gl_InstanceIndex);
    float unit = pixel_unit(), reach = HALO * max(unit, SMALLEST_UNIT) / iResolution.y;
    if (s.place.y > 1.0 - param_horizon + reach || s.place.y < -param_horizon - reach || abs(s.place.x) > 0.5 * aspect() + reach) return;
    float brightness = random(gl_InstanceIndex), age = max(-s.place.y, 0.0) / heights_per_field_unit();
    brightness = 0.30 + 0.70 * brightness * brightness * brightness;
    strength = vec3(brightness, min(sqrt(unit / SMALLEST_UNIT), 1.0) * mix(0.03, 1.0, exp(-age / 0.09)), random(gl_InstanceIndex + 4001));
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    pixels = corner * HALO;
    gl_Position = to_clip(s.place + corner * reach);
}
