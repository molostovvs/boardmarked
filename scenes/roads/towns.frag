layout(location = 0) in vec4 ink;
layout(location = 1) in vec2 around;
layout(location = 0) out vec4 color;

void main() {
    float d = dot(around, around);
    color = ink * exp(-3.0 * d) * max(1.0 - d, 0.0);
}
