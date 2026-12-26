layout(location = 0) in vec2 place;
layout(location = 0) out vec4 color;

const float STRONGEST = 0.75;

void main() {
    float across = 1.0 - place.y * place.y, ends = smoothstep(1.0, 0.75, abs(place.x));
    color = vec4(0.0, 0.0, 0.0, STRONGEST * across * across * ends);
}
