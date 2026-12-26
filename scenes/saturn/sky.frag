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

const int OCTAVES = 7;
const float WIDEST_RINGLETS = 34.0;

float ringlets(float r, float radius_per_pixel) {
    float sum = 0.0, per_radius = WIDEST_RINGLETS;
    for (int i = 0; i < OCTAVES; i++) {
        float visible = 1.0 - smoothstep(0.20, 0.55, radius_per_pixel * per_radius);
        if (visible <= 0.0) break;
        float x = r * per_radius, f = fract(x);
        int n = int(floor(x));
        sum += visible * (mix(hash(ivec2(n, i)), hash(ivec2(n + 1, i)), f * f * (3.0 - 2.0 * f)) - 0.5);
        per_radius *= 2.3;
    }
    return sum;
}

float density_of_ringlets(vec2 p) {
    float below_horizon = HORIZON - p.y;
    if (below_horizon <= 0.0) return 0.0;
    float depth = CAMERA.z * FOCAL_LENGTH / below_horizon;
    vec3 from_camera = vec3(FORWARD * depth + RIGHTWARD * p.x * depth / FOCAL_LENGTH, -CAMERA.z);
    vec2 place = CAMERA.xy + from_camera.xy;
    float r = length(place), radius_per_pixel = length(scale_on_screen(from_camera, place / r).radius_per_pixel);
    return max(1.0 + 1.1 * ringlets(r, radius_per_pixel), 0.04);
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
    }
    fragColor = vec4(mix(dark, light, iLight) + grain(fragCoord) * 1.5 / 255.0, density_of_ringlets(p) / DENSEST_RINGLETS);
}
