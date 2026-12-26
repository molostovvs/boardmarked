layout(location = 0) in vec4 ink;
layout(location = 3) in vec2 pixels_from_middle;
layout(location = 4) in float radius;
layout(location = 0) out vec4 color;

void main() {
    const vec3 PAPER = vec3(1.0, 0.985, 0.94);
    float away = length(pixels_from_middle), rim = max(0.27 * radius, 1.0);
    float whole = clamp(radius + 0.5 - away, 0.0, 1.0) * min(radius, 1.0), inside = clamp(radius - rim + 0.5 - away, 0.0, 1.0) * smoothstep(1.5, 3.0, radius);
    color = vec4(mix(ink.rgb, PAPER, inside), 1.0) * whole * iLight;
}
