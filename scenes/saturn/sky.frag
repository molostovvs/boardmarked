const vec3 NIGHT = vec3(0.010, 0.011, 0.015);
const float STAR_CELL = 96.0;

float opacity_toward_sun(float r) {
    float b_ring = smoothstep(1.52, 1.54, r) * (0.55 + 0.35 * smoothstep(1.62, 1.68, r)) * smoothstep(1.95, 1.94, r);
    float a_ring = smoothstep(2.02, 2.03, r) * 0.42 * smoothstep(2.28, 2.27, r) * (1.0 - 0.9 * smoothstep(0.012, 0.004, abs(r - GAP)));
    float c_ring = smoothstep(1.24, 1.26, r) * smoothstep(1.53, 1.52, r) * (0.10 + 0.14 * smoothstep(0.55, 0.8, noise(vec2(r * 60.0, 0.5), 7)));
    return (b_ring + a_ring + c_ring) * (0.8 + 0.4 * noise(vec2(r * 130.0, 0.5), 7));
}

float bands(float latitude) {
    float wide = sin(latitude * 13.0 + 0.6) * 0.5 + sin(latitude * 23.0 + 2.0) * 0.35;
    float narrow = noise(vec2(latitude * 42.0, 0.5), 7) - 0.5;
    return 0.5 + 0.32 * wide + 0.40 * narrow;
}

float stars(vec2 pixel) {
    vec2 cell = floor(pixel / STAR_CELL);
    ivec2 id = ivec2(cell);
    vec2 d = pixel - (cell + 0.1 + 0.8 * vec2(hash(id + 500), hash(id + 900))) * STAR_CELL;
    return pow(hash(id + 1300), 6.0) * exp(-dot(d, d) / 1.6);
}

struct Moon { vec2 place; float radius; };
const Moon FAR_MOONS[2] = Moon[](Moon(vec2(-1.28, 0.70), 0.030), Moon(vec2(-0.46, 0.585), 0.0085));

void draw_far_moon(Moon moon, vec2 p, vec2 pixel, float unit, inout vec3 dark, inout vec3 light) {
    vec2 d = (p - moon.place - vec2(0.05 * sin(loop_angle() + 9.0 * moon.radius), 0.0)) / moon.radius;
    float pixels = moon.radius * 0.5 * iResolution.y, distance_ = length(d);
    float inside = clamp((1.0 - distance_) * pixels + 0.5, 0.0, 1.0);
    if (distance_ > 1.5) return;
    vec3 normal = vec3(d, sqrt(max(1.0 - distance_ * distance_, 0.0)));
    float seas = noise(d * 2.3 + 5.0, 64) * 0.6 + noise(d * 6.0 + 9.0, 64) * 0.4;
    float day = smoothstep(-0.05, 0.9, dot(normal, normalize(vec3(0.93, 0.25, 0.10))));
    dark = mix(dark, NIGHT + param_color * (0.010 + 0.62 * day * (0.65 + 0.6 * seas)) * param_brightness, inside);
    float edge = clamp(1.4 - abs(1.0 - distance_) * pixels, 0.0, 1.0), shade = hatched(pixel, 5.0 * unit, 0.55 * smoothstep(0.35, 0.0, day));
    light = mix(light, mix(PAPER, param_color, 0.62 * max(edge, shade)), max(inside, edge));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float unit = iResolution.y / 1440.0;
    vec3 dark = NIGHT, light = PAPER;
    if (p.y > -0.5) {
        vec3 ray = normalize(vec3(FORWARD + RIGHTWARD * p.x / FOCAL_LENGTH, (p.y - HORIZON) / FOCAL_LENGTH));
        float nearest = -dot(CAMERA, ray);
        vec3 beside = CAMERA + nearest * ray;
        float miss = length(beside), inside = smoothstep(0.0, -1.5 * fwidth(miss), miss - 1.0);
        if (inside > 0.0) {
            vec3 normal = normalize(CAMERA + ray * (nearest - sqrt(max(1.0 - miss * miss, 0.0))));
            float facing = -dot(normal, ray), sun = dot(normal, TO_SUN);
            vec2 at_rings = normal.xy + TO_SUN.xy * abs(normal.z) / TO_SUN.z;
            float through_rings = 1.0 - 0.62 * opacity_toward_sun(length(at_rings));
            float day = smoothstep(-0.12, 0.95, sun) * mix(0.50, 1.0, sqrt(facing));
            float band = bands(normal.z);
            vec3 tint = param_planet * mix(vec3(0.70, 0.66, 0.61), vec3(1.10, 1.09, 1.07), band);
            float ringshine = 0.030 * exp(-2.2 * abs(normal.z)) * sqrt(facing) + 0.022 * (1.0 - facing) * (1.0 - facing);
            vec3 night_side = NIGHT + param_planet * ringshine * param_brightness;
            dark = mix(dark, night_side + tint * day * through_rings * 0.74 * param_brightness, inside);
            float tone = day * through_rings * (0.72 + 0.28 * band);
            float per_pixel = length(vec2(dFdx(normal.z), dFdy(normal.z)));
            float lines = engraved(normal.z, per_pixel, 7.5 * unit, 0.60 - 0.56 * sqrt(tone));
            float across = hatched(fragCoord, 9.0 * unit, 0.42 * smoothstep(0.42, 0.0, tone));
            float edge = smoothstep(3.0, 1.0, (1.0 - miss) / fwidth(miss) / unit);
            light = mix(light, mix(PAPER, param_planet, 0.62 * max(max(lines, across), edge)), inside);
        }
        float star = (1.0 - inside) * stars(fragCoord / unit);
        dark += 0.5 * vec3(0.9, 0.93, 1.0) * star;
        light = mix(light, param_planet, 0.8 * star);
        for (int i = 0; i < 2; i++) draw_far_moon(FAR_MOONS[i], p, fragCoord, unit, dark, light);
    }
    fragColor = vec4(mix(dark, light, iLight) + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
