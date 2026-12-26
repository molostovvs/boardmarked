layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 light;
layout(location = 0) out vec4 color;

void main() {
    float inside = max(1.0 - dot(corner, corner), 0.0);
    color = light * inside * inside + step(0.0001, inside) * grain(gl_FragCoord.xy + 7.0 * light.a * 255.0) / 255.0;
}
