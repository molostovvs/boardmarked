layout(location = 0) in vec2 place;
layout(location = 1) flat in float light;
layout(location = 0) out vec4 color;

void main() {
    float across = 1.0 - place.x * place.x, up = max(place.y, 0.0), left = 1.0 - up;
    float foot = smoothstep(-0.10, 0.07, place.y);
    float body = foot * exp(-4.2 * up) * left * left;
    float crown = smoothstep(0.02, 0.45, place.y) * exp(-1.6 * up) * left * left;
    color = vec4(light * across * across * (param_color * body + 0.62 * param_crown * crown), 1.0);
}
