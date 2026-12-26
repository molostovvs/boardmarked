layout(location = 0) in vec2 outward;
layout(location = 1) flat in float age;
layout(location = 0) out vec4 slope;

void main() {
    float radius = length(outward), inner = ring_inner(age), outer = ring_outer(age);
    float place = clamp((radius - inner) / (outer - inner), 0.0, 1.0);
    float envelope = smoothstep(0.0, 0.5, place) * smoothstep(1.0, 0.75, place);
    float left = 1.0 - age / RING_SECONDS;
    float wave = cos((outer - radius) * mix(170.0, 290.0, place * place));
    slope = vec4(outward / max(radius, 0.001) * wave * envelope * left * left * smoothstep(0.0, 1.5, age) * smoothstep(0.0, 0.07, radius), 0.0, 1.0);
}
