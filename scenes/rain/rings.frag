layout(location = 0) in float across;
layout(location = 1) in vec3 light;
layout(location = 0) out vec4 color;

void main() {
    float inside = max(1.0 - across * across, 0.0);
    color = vec4(light * inside * inside, 1.0);
}
