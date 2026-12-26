layout(location = 0) out vec2 from_center;
layout(location = 1) flat out vec4 wave;

const float SHORTEST_WAVE = 0.040, SECONDS_TO_APPEAR = 0.20, LEFT_AFTER_LONG_EXPOSURE = 0.45;

void main() {
    Drop d = drop_at(gl_InstanceIndex);
    float wave_length = SHORTEST_WAVE * (1.0 + 0.32 * d.distance);
    float reach = RING_SPEED * d.age + 2.2 * wave_length * (1.0 + 0.10 * d.age);
    from_center = reach * (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0);
    float left = 1.0 - d.age / d.life;
    float pixels_per_wave = wave_length * FOCAL_LENGTH / (d.distance * d.distance) * 0.5 * iResolution.y;
    float strength = d.strength * smoothstep(0.8, 5.0, pixels_per_wave) * left * left * smoothstep(0.0, SECONDS_TO_APPEAR + min(6.0 * exposure_beyond_normal(), 1.4), d.age);
    float waves_per_exposure = RING_SPEED * exposure_beyond_normal() / wave_length;
    strength *= mix(LEFT_AFTER_LONG_EXPOSURE, 1.0, exp(-5.0 * waves_per_exposure * waves_per_exposure));
    wave = vec4(d.age, TAU / wave_length, strength, 1.0 / (wave_length * (1.0 + 0.10 * d.age)));
    gl_Position = strength > 0.0 ? to_clip(d, vec3(from_center.x, 0.0, from_center.y)) : vec4(0.0, 0.0, 0.0, 1.0);
}
