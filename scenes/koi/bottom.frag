const vec3 STONE = vec3(0.120, 0.138, 0.130), MUD = vec3(0.012, 0.018, 0.020);

struct Stones { vec3 color; float cover; };

Stones stones(vec2 p, float share, int layer) {
    p += 0.16 * vec2(noise(p * 1.9 + 5.0), noise(p * 1.9 + 40.0));
    ivec2 cell = ivec2(floor(p));
    float highest = -1.0, height = 0.0;
    vec2 from_middle = vec2(0.0);
    ivec2 on_top = ivec2(0);
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            ivec2 id = cell + ivec2(x, y), key = id + 100 * layer;
            if (hash(key + 500) > share) continue;
            vec2 away = p - vec2(id) - 0.5 - 0.85 * (vec2(hash(key + 3000), hash(key + 7000)) - 0.5);
            vec2 shaped = turned(away, TAU * hash(key + 9000)) * vec2(1.0, mix(1.0, 1.6, hash(key + 11000)));
            float radius = mix(0.38, 0.68, hash(key + 13000)), rest = 1.0 - dot(shaped, shaped) / (radius * radius);
            float order = hash(key + 15000);
            if (rest > 0.0 && order > highest) { highest = order; height = rest; from_middle = away / radius; on_top = key; }
        }
    float lit = 0.50 + 0.55 * dot(from_middle, normalize(vec2(-0.5, 0.8))) + 0.30 * min(2.2 * height, 1.0);
    float tone = 0.35 + 0.75 * hash(on_top + 17000), moss = 0.65 + 0.70 * noise(p * 3.1 + 80.0);
    return Stones(STONE * tone * lit * moss, highest < 0.0 ? 0.0 : smoothstep(0.0, 0.38, height));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    if (iLight == 1.0) { fragColor = vec4(0.0); return; }
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    Stones small = stones(turned(p, 0.4) / 0.105, 0.90, 1), large = stones(turned(p, 1.1) / 0.20, 0.40, 2);
    vec3 color = mix(MUD, small.color * 0.75, small.cover);
    fragColor = vec4(mix(color, large.color, large.cover), 1.0);
}
