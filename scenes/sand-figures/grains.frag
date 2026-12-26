layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 tint;
layout(location = 0) out vec4 color;

const vec2 SHADOW_OFFSET = vec2(0.55, -0.60);

void main() {
    float softness = fwidth(corner.y);
    float grain = clamp((1.0 - length(corner)) / softness + 0.5, 0.0, 1.0) * tint.a;
    float shadow = 0.45 * (1.0 - smoothstep(0.5, 1.3, length(corner - SHADOW_OFFSET))) * tint.a * mix(1.0, 0.45, iLight);
    float lit = 0.88 + 0.22 * dot(corner, vec2(-0.6, 0.6));
    color = vec4(tint.rgb * lit * grain, grain + shadow * (1.0 - grain));
}
