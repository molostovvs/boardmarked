#include "wave.glsl"
layout(location = 0) in float columns_aside;
layout(location = 1) in float seconds_behind_front;
layout(location = 2) in float slant;
layout(location = 3) flat in uint waves_with_one;
layout(location = 4) flat in int is_carry;
layout(location = 5) flat in float reach;
layout(location = 0) out vec4 color;

const float FILAMENTS_OF_COLUMN = 5.0;

float filaments() {
    float columns_of_pixel = fwidth(columns_aside);
    float wave = 0.5 + 0.5 * cos(6.2831853 * FILAMENTS_OF_COLUMN * columns_aside);
    float line = wave * wave * wave;
    const float MEAN_OF_LINE = 0.3125;
    return mix(line / MEAN_OF_LINE, 1.0, smoothstep(0.15, 0.40, columns_of_pixel * FILAMENTS_OF_COLUMN));
}

void main() {
    float share = 1.0 - abs(columns_aside);
    Signal signal = signal_at(seconds_behind_front, waves_with_one);
    vec3 glow = is_carry == 1 ? param_color : param_propagate;
    float sheen = satin_sheen(slant, reach);
    float slanted = smoothstep(mix(0.35, 0.0, reach), mix(1.0, 0.30, reach), slant) * mix(0.35, 1.0, reach);
    float silk = mix(1.0, filaments(), 0.55);
    float light = slanted * (signal.level * (0.13 + 0.17 * sheen) + 0.30 * signal.crest) * silk;
    float unlit = is_carry == 1 ? slanted * (0.018 + 0.045 * sheen) * silk : 0.0;
    vec3 deep_glow = glow * mix(vec3(1.0), glow / max(max(glow.r, glow.g), max(glow.b, 0.01)), 0.45) * 1.15;
    vec3 night = deep_glow * light * param_brightness + vec3(0.80, 0.92, 1.2) * unlit;
    float cover = is_carry == 1 ? 0.88 * slanted : 0.0;
    float wash = min(param_brightness, 1.15) * (0.22 * signal.level + 0.12 * signal.crest) * slanted * mix(1.0, silk, 0.6);
    float day_cover = is_carry == 1 ? max(0.85 * slanted, wash) : wash;
    vec3 satin = mix(vec3(0.915, 0.895, 0.86), vec3(0.965, 0.955, 0.93), sheen);
    vec3 day = mix(satin, glow, wash / max(day_cover, 1e-4)) * day_cover;
    color = vec4(mix(night, day, iLight), mix(cover, day_cover, iLight)) * share;
}
