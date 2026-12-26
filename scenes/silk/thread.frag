layout(location = 0) in vec3 dye;
layout(location = 1) in vec2 from_middle_and_half_width;
layout(location = 2) in vec2 strength_and_crossing;
layout(location = 3) in vec2 sheen_and_twist;
layout(location = 0) out vec4 color;

const float STRANDS_ACROSS = 1.3;

void main() {
    float from_middle = from_middle_and_half_width.x, half_width = from_middle_and_half_width.y;
    float strength = strength_and_crossing.x, crossing = strength_and_crossing.y, sheen = sheen_and_twist.x, twist = sheen_and_twist.y;
    float cover = clamp(half_width - abs(from_middle) + 0.5, 0.0, 1.0);
    float room_for_shape = smoothstep(0.8, 2.4, half_width), room_for_strands = smoothstep(2.0, 6.0, half_width);

    float x = clamp(from_middle / half_width, -1.0, 1.0), facing = mix(0.8, sqrt(1.0 - x * x), room_for_shape);
    x *= room_for_shape;
    float strand = 0.5 + 0.5 * room_for_strands * sin(TAU * (STRANDS_ACROSS * asin(0.98 * x) + twist));
    float shine = sheen * smoothstep(0.35, 1.0, 0.1 + 0.9 * facing - 0.35 * x) * (0.75 + 0.5 * strand);

    vec3 pale_dye = mix(dye, vec3(1.0), 0.12);
    vec3 night = dye * pale_dye * (0.13 + 0.23 * facing) * (0.8 + 0.4 * strand) + 0.70 * pale_dye * shine;
    vec3 day = mix(dye * dye, dye, 0.55 + 0.35 * facing) * (0.94 + 0.08 * strand) + 0.22 * shine;
    float shadow = smoothstep(1.5, 0.9, abs(from_middle) / half_width) * smoothstep(0.0, 0.3, crossing) * mix(0.6, 0.28, iLight);
    color = vec4(mix(night, day, iLight) * cover, cover + (1.0 - cover) * shadow) * strength;
}
