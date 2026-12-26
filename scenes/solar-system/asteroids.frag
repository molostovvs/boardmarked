layout(location = 0) in vec2 pixels_from_middle;
layout(location = 1) flat in vec4 shine;
layout(location = 2) flat in vec2 half_length_and_radius;
layout(location = 0) out vec4 color;

void main() {
    vec2 from_streak = vec2(max(abs(pixels_from_middle.x) - half_length_and_radius.x, 0.0), pixels_from_middle.y) / half_length_and_radius.y;
    float inside = max(1.0 - dot(from_streak, from_streak), 0.0);
    color = shine * inside * inside;
}
