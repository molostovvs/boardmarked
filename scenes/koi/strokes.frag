layout(location = 0) in vec3 around_and_across;
layout(location = 1) flat in vec3 tone_key_and_pixel;
layout(location = 0) out vec4 color;

void main() {
    vec2 around = normalize(around_and_across.xy);
    float across = around_and_across.z, key = tone_key_and_pixel.y, soft = max(0.12, 0.7 * tone_key_and_pixel.z);
    float pressure = smoothstep(0.30, 0.75, noise(1.6 * around + key + 20.0));
    float half_width = mix(0.10, 0.80, pressure * pressure) * (0.85 + 0.3 * noise(14.0 * around + key));
    float shape = smoothstep(half_width + soft, half_width - soft, abs(across + 0.3 * (noise(2.2 * around + key + 50.0) - 0.5)));
    float hairs = smoothstep(0.15, 0.60, noise(vec2(across * 3.5 + key, 9.0 * (around.x + around.y))) + 0.5 * pressure);
    float lifted = smoothstep(0.02, 0.30, pressure);
    color = vec4(INK, 1.0) * tone_key_and_pixel.x * shape * hairs * lifted * iLight;
}
