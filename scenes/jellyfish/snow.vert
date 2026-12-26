layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec2 light_and_pixels;

void main() {
    vec4 chance = random(gl_InstanceIndex, 7001), chance2 = random(gl_InstanceIndex, 7002);
    float nearness = pow(chance.w, 5.0), unit = iResolution.y / 1440.0;
    float falls = 3.0 + floor(9.0 * chance2.x + 9.0 * nearness), t = TAU * iTime / LOOP_SECONDS;
    vec2 at = vec2(chance.x, fract(chance.y - falls * iTime / LOOP_SECONDS)) * 2.2 - 1.1;
    at.x *= iResolution.x / iResolution.y;
    at += (0.02 + 0.03 * nearness) * vec2(sin(t * floor(12.0 + 27.0 * chance2.y) + TAU * chance2.z), cos(t * floor(15.0 + 24.0 * chance2.z) + TAU * chance2.y));
    float blurred = step(0.95, chance2.w);
    float pixels = (mix(1.3, 3.2, nearness) + 13.0 * blurred * chance.z) * unit + 0.6;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    float twinkle = 0.7 + 0.3 * sin(t * floor(60.0 + 120.0 * chance.z) + TAU * chance.x);
    light_and_pixels = vec2(mix(mix(0.05, 0.30, chance.z * chance.z) * twinkle, 0.018, blurred), pixels);
    at += corner * pixels * 2.0 / iResolution.y;
    gl_Position = vec4(at.x * iResolution.y / iResolution.x, at.y, 0.0, 1.0);
}
