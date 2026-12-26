layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 light;
layout(location = 0) out vec4 color;

void main() {
    float r2 = dot(corner, corner), edge = max(1.0 - r2, 0.0);
    float halo = edge * edge * (0.05 + 0.012 / (r2 + 0.03));
    float core = exp(-r2 / (light.w * light.w));
    color = vec4(light.rgb * halo + mix(light.rgb, vec3(1.0, 0.95, 0.8) * light.r, 0.4) * core, 0.0);
}
