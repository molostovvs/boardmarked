layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 light;
layout(location = 2) flat in float halation;
layout(location = 0) out vec4 color;

const float HALO_RADIUS = 9.0, HALO_WIDTH = 1.1;

void main() {
    float d = dot(corner, corner), shine = exp(-1.6 * d);
    if (halation > 0.0) {
        float away = sqrt(d), from_ring = (away - HALO_RADIUS) / HALO_WIDTH;
        float glow = 0.055 * exp(-0.35 * away) * smoothstep(12.0, 6.0, away);
        shine += halation * (glow + 0.022 * iLight * (exp(-from_ring * from_ring) + smoothstep(HALO_RADIUS, 2.0, away)));
    }
    if (shine < 0.002) discard;
    float silver = clamp(1.35 * light.a * shine, 0.0, 0.88);
    color = mix(vec4(light.rgb * shine, 0.0), vec4(SILVER * silver, silver), iLight);
}
