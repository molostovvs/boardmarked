layout(location = 0) in vec2 place;
layout(location = 1) in float opacity;
layout(location = 0) out vec4 color;

const int OCTAVES = 7;
const float WIDEST_RINGLETS = 34.0;
const float SPECKS_END = 1.25, CELLS_NEAREST = 900.0, LINES_APART = 7.5;

struct OnScreen { vec2 radius_per_pixel, along_per_pixel; float depth; };

OnScreen scale_on_screen(vec3 from_camera, vec2 outward) {
    vec2 forward_along = vec2(outward.y, -outward.x);
    float depth = dot(from_camera.xy, FORWARD), aside = dot(from_camera.xy, RIGHTWARD);
    float per_pixel = 2.0 / iResolution.y;
    vec2 per_x = RIGHTWARD * depth / FOCAL_LENGTH * per_pixel;
    vec2 per_y = (FORWARD * depth + RIGHTWARD * aside) * depth / (FOCAL_LENGTH * CAMERA.z) * per_pixel;
    return OnScreen(vec2(dot(per_x, outward), dot(per_y, outward)), vec2(dot(per_x, forward_along), dot(per_y, forward_along)), depth);
}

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

float specks(vec2 place_in_flow, mat2 to_pixels, float cells_per_radius, float cells_along, int layer, float share, float size) {
    int around = int(FLOW_IN_LOOP * cells_along);
    vec2 cells = vec2(cells_per_radius, float(around) / FLOW_IN_LOOP), p = place_in_flow * cells;
    ivec2 cell = ivec2(floor(p)), id = ivec2(cell.x + layer * 7919, (cell.y + around) % around);
    vec2 center = 0.14 + 0.72 * vec2(hash(id), hash(id + 3001));
    vec2 inside = min(fract(p), 1.0 - fract(p)), d = to_pixels * ((fract(p) - center) / cells);
    float not_cut = smoothstep(0.0, 0.16, min(inside.x, inside.y));
    float bigness = hash(id + 7001), radius = (0.35 + 1.5 * bigness * bigness * bigness) * size;
    return not_cut * clamp(8.0 * (share - hash(id + 9001)), 0.0, 1.0) * (0.35 + 0.75 * bigness) * clamp(0.55 + 0.45 * size + radius - length(d), 0.0, 1.0);
}

float specks_of_level(vec2 place_in_flow, mat2 to_pixels, int level, float share, float size) {
    float cells_per_radius = CELLS_NEAREST * exp2(-float(level)), cells_along = CELLS_NEAREST * exp2(-0.5 * float(level));
    return max(max(
        specks(place_in_flow, to_pixels, cells_per_radius, cells_along, 3 * level, share, size),
        specks(place_in_flow, to_pixels, cells_per_radius * 0.71, cells_along * 1.13, 3 * level + 1, share, size)),
        specks(place_in_flow, to_pixels, cells_per_radius * 1.27, cells_along * 0.63, 3 * level + 2, share, size));
}

float in_front_of_planet(vec3 from_camera) {
    float way = length(from_camera), nearest = -dot(CAMERA, from_camera) / way;
    float miss = length(CAMERA + from_camera * clamp(nearest / way, 0.0, 1.0));
    return smoothstep(0.0, 1.5 * fwidth(miss), miss - 1.0);
}

void main() {
    vec3 from_camera = vec3(place, 0.0) - CAMERA;
    float r = length(place), away = length(from_camera), along = atan(-place.x, -place.y) * -CAMERA.y;
    OnScreen scale = scale_on_screen(from_camera, place / r);
    float radius_per_pixel = length(scale.radius_per_pixel);
    float seen = in_front_of_planet(from_camera);

    float here = r < 2.21 ? opacity : 0.42 * smoothstep(3.0, 2.45, r);
    float cover = here * max(1.0 + 1.1 * ringlets(r, radius_per_pixel), 0.04);
    cover *= mix(1.0, clumps(r, along), 0.8 * smoothstep(2.2, 0.3, away));
    float gap = share_of_gap(r, along, 0.8 * radius_per_pixel);
    cover = clamp(cover * (1.0 - 0.98 * gap), 0.0, 1.0);
    float sun = sunlight_behind_planet(vec3(place, 0.0));

    float as_specks = smoothstep(SPECKS_END, 0.22 * SPECKS_END, away), sparkle = 0.0;
    if (as_specks > 0.0 && iLight < 1.0) {
        mat2 to_pixels = inverse(mat2(scale.radius_per_pixel.x, scale.along_per_pixel.x, scale.radius_per_pixel.y, scale.along_per_pixel.y));
        vec2 place_in_flow = vec2(r, along + FLOW_IN_LOOP * iTime / LOOP_SECONDS);
        float size = mix(0.35, 1.0, smoothstep(0.9, 0.2, away)) * iResolution.y / 1440.0;
        float level = max(2.0 * log2(scale.depth / 0.17), 0.0), finer = 1.0 - fract(level);
        sparkle = finer * specks_of_level(place_in_flow, to_pixels, int(level), param_ice * cover, size)
                + (1.0 - finer) * specks_of_level(place_in_flow, to_pixels, int(level) + 1, param_ice * cover, size);
    }

    float slant = min(away / CAMERA.z, 9.0);
    float hides = 1.0 - pow(1.0 - 0.98 * cover, slant);
    float glow = cover * mix(0.60, 0.17, as_specks) + sparkle * as_specks * 0.52;
    vec4 dark = vec4(param_color * glow * mix(0.025, 1.0, sun) * param_brightness, max(hides, sparkle)) * seen;

    float darkness = mix(0.62, 0.38 - 0.30 * cover, sun) * (1.0 - gap), shore = 4.0 * gap * (1.0 - gap);
    float ink = 0.62 * max(engraved(r, radius_per_pixel, LINES_APART * iResolution.y / 1440.0, darkness), shore);
    vec4 light = vec4(mix(PAPER, param_color, ink), smoothstep(0.0, 0.05, here)) * seen;
    light.rgb *= smoothstep(0.0, 0.05, here);
    color = mix(dark, light, iLight);
}
