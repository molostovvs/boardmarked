layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec2 light_and_pixels;
layout(location = 0) out vec4 density;

void main() {
    float r = length(corner), inside = clamp((1.0 - r) * light_and_pixels.y * 0.8, 0.0, 1.0);
    float speck = max(1.0 - r * r, 0.0);
    density = vec4(light_and_pixels.x * mix(speck, inside, 0.5 * smoothstep(3.0, 8.0, light_and_pixels.y) + 0.5 * iLight), 0.0, 0.0, 0.0);
}
