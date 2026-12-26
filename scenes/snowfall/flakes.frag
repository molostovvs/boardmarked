layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 light;
layout(location = 2) flat in vec4 shape;
layout(location = 0) out vec4 color;

void main() {
    vec2 p = vec2(corner.x, sign(corner.y) * max(abs(corner.y) * shape.w - (shape.w - 1.0), 0.0));
    float angle = atan(p.y, p.x) + shape.x, radius = length(p);
    float outline = 0.72 + (1.0 - shape.y) * (0.16 * sin(3.0 * angle + 6.0 * shape.z) + 0.10 * sin(5.0 * angle - 9.0 * shape.z));
    float softness = mix(0.42, 0.22, shape.y);
    float clumps = 0.72 + 0.28 * sin(4.0 * p.x * cos(shape.x) + 4.0 * p.y * sin(shape.x) + 9.0 * shape.z) * cos(5.0 * p.y * cos(shape.x) - 5.0 * p.x * sin(shape.x));
    float inside = smoothstep(outline + softness, outline - softness, radius) * mix(clumps, 0.82 + 0.18 * radius, shape.y);
    float streak = 1.0 - (1.0 - 1.0 / shape.w) * corner.y * corner.y;
    color = light * inside * streak * step(radius, 1.0);
}
