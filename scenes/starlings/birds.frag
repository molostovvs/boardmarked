layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 ink;
layout(location = 2) flat in float sharpness;
layout(location = 0) out vec4 color;

void main() {
    float out_on_wing = abs(corner.y);
    float body = 0.62 * sqrt(max(1.0 - 18.0 * corner.y * corner.y, 0.0)) - abs(corner.x - 0.05);
    float wing = 0.40 * (1.0 - out_on_wing) + 0.06 - abs(corner.x - 0.35 + 1.15 * out_on_wing);
    float coverage = clamp(max(body, wing) * sharpness + 0.5, 0.0, 1.0) * ink.a;
    color = vec4(ink.rgb * coverage, coverage);
}
