#include "wave.glsl"
layout(location = 0) in vec2 across_and_half_width;
layout(location = 1) in float seconds_behind_front;
layout(location = 2) in float slant;
layout(location = 3) flat in uint waves_with_one;
layout(location = 4) flat in int is_carry;
layout(location = 5) flat in float reach;
layout(location = 6) flat in float share_of_drawn_width;
layout(location = 0) out vec4 color;

const vec3 SHADE = vec3(0.45, 0.40, 0.33);

void main() {
    float across = abs(across_and_half_width.x), half_width = across_and_half_width.y;
    float cover = clamp(half_width + 0.5 - across, 0.0, 1.0);
    float shadow = 0.55 * (1.0 - smoothstep(half_width, half_width + SHADOW * height_unit() + 0.5, across));
    float from_middle = min(across / (half_width + 0.5), 1.0);
    float round_light = sqrt(1.0 - from_middle * from_middle);
    Signal signal = signal_at(seconds_behind_front, waves_with_one);
    float sheen = satin_sheen(slant, reach);

    vec3 glow = is_carry == 1 ? param_color : param_propagate;
    vec3 silk = vec3(0.125, 0.140, 0.175) * (0.75 + 1.2 * sheen);
    float weight = mix(0.60, 1.0, smoothstep(0.0, 0.03, slant));
    vec3 lit = (glow * (0.60 + 0.36 * sheen) + vec3(0.10, 0.09, 0.07) * sheen) * weight + (glow * 0.4 + 0.25) * signal.crest;
    vec3 night = mix(silk, lit * param_brightness, signal.level) * (0.45 + 0.55 * round_light);

    vec3 pale = vec3(0.80, 0.775, 0.735) + 0.07 * sheen;
    vec3 ink = mix(glow, vec3(1.0), 0.16 * sheen) - 0.12 * signal.crest;
    vec3 day = mix(pale, mix(pale, ink, min(param_brightness, 1.0) * mix(weight, 1.0, 0.35)), signal.level) + 0.10 * (round_light - 0.6);

    float day_cover = cover * share_of_drawn_width;
    float night_alpha = max(cover, shadow), day_alpha = max(day_cover, 0.12 * shadow);
    vec4 night_color = vec4(night * cover, night_alpha), day_color = vec4(day * day_cover + SHADE * (day_alpha - day_cover), day_alpha);
    color = mix(night_color, day_color, iLight);
}
