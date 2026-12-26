layout(location = 0) in vec2 place;
layout(location = 1) in float light;
layout(location = 0) out vec4 density;

void main() {
    float across = place.x / place.y, line = max(1.0 - across * across, 0.0);
    density = vec4(0.46, 0.14, 0.0, 0.0) * light * line * line;
}
