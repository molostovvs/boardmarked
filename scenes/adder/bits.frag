#include "wave.glsl"
layout(location = 0) in vec2 from_center;
layout(location = 1) flat in float seconds_behind_front;
layout(location = 2) flat in uint waves_with_one;
layout(location = 3) flat in float radius;
layout(location = 0) out vec4 color;

void main() {
    float cover = clamp(radius + 0.5 - length(from_center), 0.0, 1.0);
    Signal signal = signal_at(seconds_behind_front, waves_with_one);
    vec3 night = mix(vec3(0.12, 0.13, 0.16), (param_color * 0.85 + 0.3 * signal.crest) * param_brightness, signal.level);
    vec3 day = mix(vec3(0.80, 0.775, 0.735), param_color, signal.level);
    color = vec4(mix(night, day, iLight), 1.0) * cover;
}
