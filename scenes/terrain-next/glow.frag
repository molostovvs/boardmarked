layout(location = 0) in float light;
layout(location = 0) out vec4 color;

void main() {
    color = vec4(light);
}
