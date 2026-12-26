layout(location = 0) in vec3 dye;
layout(location = 1) in vec2 from_middle_and_half_width;
layout(location = 2) in vec3 strength_shadow_and_clearness;
layout(location = 3) in vec3 sheen_twist_and_light;
layout(location = 0) out vec4 color;

const float STRANDS_ACROSS = 1.3;

vec4 shadow(float half_widths_away, float strength) {
    float darkness = smoothstep(1.0, 0.0, half_widths_away) * strength * mix(0.62, 0.26, iLight);
    return vec4(vec3(0.16, 0.13, 0.11) * iLight, 1.0) * darkness;
}

void main() {
    float from_middle = from_middle_and_half_width.x, half_width = from_middle_and_half_width.y, strength = strength_shadow_and_clearness.x;
    if (strength_shadow_and_clearness.y > 0.5) {
        color = shadow(abs(from_middle) / half_width, strength);
        return;
    }
    float cover = clamp(half_width - abs(from_middle) + 0.5, 0.0, 1.0);
    float room_for_shape = smoothstep(0.8, 2.4, half_width), room_for_strands = smoothstep(2.0, 6.0, half_width);

    float x = clamp(from_middle / half_width, -1.0, 1.0), facing = mix(0.8, sqrt(1.0 - x * x), room_for_shape);
    x *= room_for_shape;
    float strand = 0.5 + 0.5 * room_for_strands * sin(TAU * (STRANDS_ACROSS * asin(0.98 * x) + sheen_twist_and_light.y));
    float shine = sheen_twist_and_light.x * smoothstep(0.35, 1.0, 0.1 + 0.9 * facing - 0.35 * x) * (0.75 + 0.5 * strand);

    vec3 pale_dye = mix(dye, vec3(1.0), 0.12);
    vec3 night = dye * pale_dye * (0.13 + 0.23 * facing) * (0.8 + 0.4 * strand) + 0.70 * pale_dye * shine;
    vec3 day = mix(dye * dye, dye, 0.55 + 0.35 * facing) * (0.94 + 0.08 * strand) + 0.22 * shine;
    night *= sheen_twist_and_light.z;
    day *= mix(1.0, sheen_twist_and_light.z, 0.35);
    color = vec4(mix(air_color(), mix(night, day, iLight), strength_shadow_and_clearness.z), 1.0) * cover * strength;
}
