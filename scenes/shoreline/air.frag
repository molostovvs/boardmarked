float lattice(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    return float(n >> 8) / 16777215.0;
}

float noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(lattice(cell), lattice(cell + ivec2(1, 0)), f.x), mix(lattice(cell + ivec2(0, 1)), lattice(cell + ivec2(1, 1)), f.x), f.y);
}

float streaks(vec2 p) {
    vec2 q = vec2(p.x * 1.7, p.y * 26.0 + 0.5 * noise(vec2(p.x * 2.0, 3.0)));
    float sum = 0.0, weight = 0.5;
    for (int i = 0; i < 5; i++) {
        sum += weight * noise(q + 50.0);
        q = mat2(1.0, 0.04, -0.3, 1.0) * q * vec2(2.3, 1.9) + 17.0;
        weight *= 0.52;
    }
    return sum;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = vec2((fragCoord.x - 0.5 * iResolution.x) / iResolution.y, fragCoord.y / iResolution.y - param_horizon);
    float up = abs(p.y) * (p.y < 0.0 ? 0.45 : 1.0);
    float low = smoothstep(0.0, 0.03, up) * smoothstep(0.26, 0.06, up);
    float cloud = smoothstep(0.42, 0.86, streaks(vec2(p.x, up))) * low;
    vec3 light = sky(vec2(p.x, up));
    vec3 night = light * (1.0 - 0.42 * cloud) + param_glow * near_the_glow(p.x) * 0.10 * cloud * exp(-up / 0.05);
    vec3 morning = mix(light, mix(vec3(0.80, 0.84, 0.86), param_glow, 0.35), 0.45 * cloud);
    fragColor = vec4(mix(night, morning, iLight), cloud);
}
