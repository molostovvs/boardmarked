layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 ink;
layout(location = 2) flat in vec2 kind;
layout(location = 0) out vec4 color;

void main() {
    float coverage = clamp((1.0 - abs(place.x)) / max(fwidth(place.x), 0.001), 0.0, 1.0);
    if (kind.x > 0.5 && place.y > 0.76) {
        float strands = noise(vec2(place.x * 2.5 + 30.0 * kind.y, place.y * 90.0 + 5.0 * abs(place.x)));
        coverage *= smoothstep(0.15, 0.6, strands + 0.7 - abs(place.x));
    }
    color = vec4(ink.rgb * coverage, coverage);
}
