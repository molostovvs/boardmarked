layout(location = 0) in vec2 place;
layout(location = 1) in vec2 along;
layout(location = 2) flat in vec3 size_and_strength;
layout(location = 3) flat in vec2 birth;
layout(location = 4) flat in uvec2 kind_and_number;
layout(location = 0) out vec4 color;

const uint FEATHER = 2u;

struct Sample { vec2 along; float brightness; float cover; };

Sample stem(vec2 at) {
    float half_width = size_and_strength.y;
    return Sample(along, 0.42, 0.7 * smoothstep(half_width + 0.25, half_width - 0.25, abs(at.y)) * step(0.0, at.x) * step(at.x, size_and_strength.x));
}

float silk_at(vec2 at) {
    float own = float(kind_and_number.y % 4096u);
    return 0.55 * noise(vec2(at.x * 0.05 + own, at.y * 0.9 + own * 3.0)) + 0.45 * noise(vec2(at.x * 0.10, at.y * 2.2 - own));
}

Sample feather(vec2 at, float silk) {
    float v = at.x / size_and_strength.x, own = float(kind_and_number.y % 4096u);
    if (v <= 0.0 || v >= 1.0) return Sample(vec2(1.0, 0.0), 0.0, 0.0);
    float y = at.y / max(1.7 * size_and_strength.y * pow(v, 0.45) * pow(1.0 - v, 0.65), 0.05);
    float torn_edge = 0.55 + 0.6 * noise(vec2(at.x * 0.55 - abs(at.y) * 1.3, own + 7.0 * sign(at.y)));
    float rim = smoothstep(0.35, 0.0, abs(y - 0.35));
    float brightness = clamp(0.16 + 0.85 * silk * silk + 0.5 * rim * silk + 0.22 * v, 0.0, 1.0);
    return Sample(normalize(along + 0.35 * y * vec2(-along.y, along.x)), brightness, smoothstep(torn_edge, torn_edge - 0.25, abs(y)) * (0.45 + 0.55 * silk));
}

void main() {
    const int SAMPLES = 4;
    const vec2 ROTATED_GRID[SAMPLES] = vec2[](vec2(-0.125, -0.375), vec2(0.375, -0.125), vec2(0.125, 0.375), vec2(-0.375, 0.125));
    const float WIDTH_OF_FILTER = 1.15;
    vec2 right = dFdx(place) * WIDTH_OF_FILTER, up = dFdy(place) * WIDTH_OF_FILTER;
    float born = mix(birth.x, birth.y, clamp(place.x / size_and_strength.x, 0.0, 1.0));
    float silk = kind_and_number.x == FEATHER ? silk_at(place) : 0.0;
    color = vec4(0.0);
    for (int i = 0; i < SAMPLES; i++) {
        vec2 at = place + right * ROTATED_GRID[i].x + up * ROTATED_GRID[i].y;
        Sample s = kind_and_number.x == FEATHER ? feather(at, silk) : stem(at);
        color += ice_texel(s.along, s.brightness, born, s.cover * size_and_strength.z);
    }
    color /= float(SAMPLES);
}
