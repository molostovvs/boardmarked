layout(location = 0) in vec3 place;
layout(location = 0) out vec4 color;

void main() {
    vec2 inside = max(1.0 - place.xy * place.xy, 0.0);
    color = vec4(0.10 * place.z * inside.x * inside.y * inside.y);
}
