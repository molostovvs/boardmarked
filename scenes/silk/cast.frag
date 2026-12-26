layout(location = 1) in vec2 from_middle_and_half_width;
layout(location = 2) in vec2 strength_and_crossing;
layout(location = 0) out vec4 color;

const float HALF_WIDTHS_REACHED = 4.0;

void main() {
    float half_widths_away = abs(from_middle_and_half_width.x) / from_middle_and_half_width.y;
    float shadow = smoothstep(HALF_WIDTHS_REACHED, 0.0, half_widths_away) * smoothstep(0.0, 0.25, strength_and_crossing.y) * strength_and_crossing.x;
    color = vec4(vec3(0.16, 0.13, 0.11) * iLight, 1.0) * shadow * mix(0.62, 0.26, iLight);
}
