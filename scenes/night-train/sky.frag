const float DISK_HEIGHT = 0.42;
const float DISK_RADIUS = 0.032, STAR_CELL = 82.0, VEILS_IN_A_TILE = 10.0;

float smooth_noise(vec2 p) {
    ivec2 i = ivec2(floor(p)) + 1000;
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + ivec2(1, 0)), f.x), mix(hash(i + ivec2(0, 1)), hash(i + 1), f.x), f.y);
}

float stars(vec2 pixel) {
    vec2 cell = floor(pixel / STAR_CELL);
    ivec2 id = ivec2(cell);
    vec2 d = pixel - (cell + 0.1 + 0.8 * vec2(hash(id + 500), hash(id + 900))) * STAR_CELL;
    return pow(hash(id + 1300), 7.0) * exp(-dot(d, d) / 1.5);
}

float veils(vec2 p) {
    float a = TAU * iTime / LOOP_SECONDS;
    vec2 q = vec2(p.x * 0.55, p.y * 2.6) + 1.2 * vec2(cos(a), 0.35 * sin(a));
    return texture(iChannel0, q / VEILS_IN_A_TILE).b;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    if (p.y < height_on_screen(GROUND[MOUNTAINS], MOUNTAINS) - 0.004) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    float up = max(p.y - HORIZON, 0.0), cloud = smoothstep(0.35, 0.8, veils(p));
    vec3 zenith = mix(vec3(0.0130, 0.0185, 0.0320), vec3(0.868, 0.892, 0.908), iLight);
    vec3 low = mix(mist_color(p.x), vec3(0.968, 0.958, 0.932), iLight);
    vec3 color = mix(zenith, low, exp(-1.9 * up));
    vec2 to_disk = p - vec2(disk_across(), DISK_HEIGHT);
    float d = length(to_disk);
    float disk = d > DISK_RADIUS + 0.007 ? 0.0 : smoothstep(DISK_RADIUS + 0.007, DISK_RADIUS - 0.007, d) * (1.0 - 0.75 * cloud) * (0.82 + 0.3 * smooth_noise(to_disk * 55.0));
    float halo = 0.35 * exp(-d * 6.0) + 0.25 * exp(-d * 1.9);
    vec3 disk_light = mix(vec3(0.52, 0.55, 0.57), vec3(0.075, 0.068, 0.050), iLight);
    color += disk_light * (disk + halo * mix(0.26, 0.65, iLight));
    color *= 1.0 + mix(0.8, -0.055, iLight) * (cloud - 0.4) * exp(-0.8 * up);
    float clear = (1.0 - iLight) * (1.0 - 0.9 * cloud) * smoothstep(0.3, 1.0, up) * smoothstep(0.1, 0.7, d);
    if (clear > 0.0) color += 0.42 * vec3(0.82, 0.90, 1.0) * clear * stars(fragCoord * 1440.0 / iResolution.y);
    fragColor = vec4(color + grain(fragCoord), 1.0);
}
