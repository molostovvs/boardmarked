float tiled_noise(vec2 p, ivec2 tile) {
    vec2 left = floor(p), f = p - left;
    ivec2 a = ((ivec2(left) % tile) + tile) % tile, b = (a + 1) % tile;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(a), hash(ivec2(b.x, a.y)), f.x), mix(hash(ivec2(a.x, b.y)), hash(b), f.x), f.y);
}

float at(vec2 uv, ivec2 cells, vec2 moved) { return tiled_noise(uv * vec2(cells) + moved, cells); }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    float bend = at(uv, ivec2(12, 10), vec2(0.0));
    float mist = 0.50 * at(uv, ivec2(16, 16), vec2(bend)) + 0.32 * at(uv, ivec2(40, 34), vec2(1.7 * bend)) + 0.18 * at(uv, ivec2(100, 60), vec2(2.5 * bend));
    float meadows = (at(uv, ivec2(10, 10), vec2(0.0)) + 0.6 * at(uv, ivec2(50, 44), vec2(0.0))) / 1.6;
    float clouds = 0.55 * at(uv, ivec2(10, 10), vec2(0.0)) + 0.30 * at(uv, ivec2(23, 23), vec2(0.0)) + 0.15 * at(uv, ivec2(51, 51), vec2(0.0));
    fragColor = vec4(mist, meadows, clouds, 1.0);
}
