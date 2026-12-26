const float WIDTH_OF_FRONT = 0.055, LIGHT_AHEAD_OF_FRONT = 0.013;
const vec3 HAZE = vec3(0.105, 0.135, 0.180), CLOUD_SHADOW = vec3(0.795, 0.848, 0.910);

struct Surface { float moonlight, sky, land, off_shore, height; };

float light_of_front(vec2 place) {
    float away = distance_from_root(iChannel1, place, root_now()), age = front() - away;
    float can_be_reached = smoothstep(1.06, 1.02, away);
    return can_be_reached * exp(-abs(age) / (age > 0.0 ? WIDTH_OF_FRONT : LIGHT_AHEAD_OF_FRONT));
}

vec3 night(Surface s, vec2 p, float distance_, float front_light, vec3 lamps) {
    float open = s.sky * s.sky, snow = smoothstep(0.24, 0.40, s.height), far = smoothstep(1.2, 4.2, distance_);
    vec3 ground = mix(vec3(0.012, 0.018, 0.030), vec3(0.050, 0.066, 0.092), open);
    ground += param_relief * mix(vec3(0.215, 0.275, 0.355), vec3(0.44, 0.48, 0.55), snow) * pow(s.moonlight, 1.3);
    float glint = exp(-1.5 * length((p - vec2(-0.75, 1.0)) / vec2(0.8, 0.9)));
    vec3 sea = vec3(0.010, 0.020, 0.034) + vec3(0.30, 0.36, 0.41) * glint * (0.7 + 0.6 * s.sky) + vec3(0.040, 0.058, 0.070) * exp(-14.0 * s.off_shore);
    vec3 color = mix(mix(sea, ground, s.land), HAZE, 0.45 * far * far);
    color += 0.17 * lamps * mix(0.25, 0.35 + 0.9 * s.moonlight + 0.5 * s.sky, s.land);
    return color + param_color * vec3(0.54, 0.42, 0.295) * front_light * mix(0.04, 0.10 + 0.60 * s.moonlight + 0.22 * open, s.land);
}

float ground_above(vec2 p, float height) { return height_in(textureLod(iChannel3, map_of(ground_at(p, height).xy), 0.0)) - height; }

vec3 place_seen_and_certainty(vec2 p, float roughly) {
    const float SMALL_STEP = 0.002, LEAST_SLOPE = 0.15, FARTHEST = 0.01, LARGEST_ERROR = 0.0012;
    const int STEPS = 2;
    float height = roughly, above = ground_above(p, height), slope = 1.0;
    for (int i = 0; i < STEPS; i++) {
        slope = (above - ground_above(p, height + SMALL_STEP)) / SMALL_STEP;
        height += clamp(above / max(slope, LEAST_SLOPE), -FARTHEST, FARTHEST);
        above = ground_above(p, height);
    }
    return vec3(ground_at(p, height).xy, smoothstep(LARGEST_ERROR, 0.5 * LARGEST_ERROR, abs(above)) * smoothstep(LEAST_SLOPE, 2.0 * LEAST_SLOPE, slope));
}

float smooth_distance_from_root(vec2 place) {
    vec2 size = vec2(textureSize(iChannel1, 0)) / vec2(1.0, float(FLOODS / 2));
    vec2 q = map_of(place) * size - 0.5, f = fract(q), cell = floor(q), g = 1.0 - f;
    vec2 first = g * g * g / 6.0, second = 2.0 / 3.0 - f * f * (1.0 - 0.5 * f), last = f * f * f / 6.0;
    vec2 near = first + second, far = 1.0 - near, half_texel = 0.5 / size;
    vec2 low = clamp((cell - 0.5 + second / near) / size, half_texel, 1.0 - half_texel), high = clamp((cell + 1.5 + last / far) / size, half_texel, 1.0 - half_texel);
    low = vec2(low.x - 0.5, low.y) * LAND;
    high = vec2(high.x - 0.5, high.y) * LAND;
    int root = root_now();
    float south = mix(distance_from_root(iChannel1, low, root), distance_from_root(iChannel1, vec2(high.x, low.y), root), far.x);
    float north = mix(distance_from_root(iChannel1, vec2(low.x, high.y), root), distance_from_root(iChannel1, high, root), far.x);
    return mix(south, north, far.y);
}

float ink_of_lines(vec2 p, float roughly) {
    const float LINES = 6.0, APART = 0.022, STEEPEST = 0.008, NO_INK_BEYOND = 0.045;
    float rough_age = front() - distance_from_root(iChannel1, ground_at(p, roughly).xy, root_now());
    if (rough_age < -NO_INK_BEYOND || rough_age > (LINES - 1.0) * APART + NO_INK_BEYOND) return 0.0;
    vec3 place = place_seen_and_certainty(p, roughly);
    float away = smooth_distance_from_root(place.xy), age = front() - away, per_pixel = max(fwidth(away), 1e-6);
    float line = clamp(round(age / APART), 0.0, LINES - 1.0);
    float half_width = line == 0.0 ? max(1.5 * pixels_of_1440(), 0.8) : max(0.8 * pixels_of_1440(), 0.5), strength = line == 0.0 ? 0.9 : 0.55 * (1.0 - line / LINES);
    float is_flat_enough = smoothstep(2.0 * STEEPEST, STEEPEST, per_pixel), can_be_reached = smoothstep(1.06, 1.02, away);
    return place.z * is_flat_enough * can_be_reached * strength * clamp(half_width + 0.5 - abs(age - line * APART) / per_pixel, 0.0, 1.0);
}

float warmth_behind_front(vec2 place) {
    float away = distance_from_root(iChannel1, place, root_now()), age = front() - away;
    return smoothstep(1.06, 1.02, away) * smoothstep(-0.002, 0.004, age) * exp(-max(age, 0.0) / 0.08);
}

vec3 day(Surface s, vec2 p, float cloud) {
    float shade = smoothstep(0.570, 0.650, cloud);
    float light = clamp(0.62 + param_relief * (1.15 * (s.moonlight - MOON.z) * (1.0 - 0.35 * shade) + 0.70 * (s.sky - 0.80)), -0.4, 1.0);
    vec3 paper = mix(vec3(0.910, 0.930, 0.868), vec3(0.985, 0.968, 0.930), smoothstep(0.02, 0.20, s.height));
    vec3 ground = paper * mix(vec3(0.770, 0.805, 0.835), vec3(1.0), light);
    vec3 sea = mix(vec3(0.735, 0.825, 0.850), vec3(0.835, 0.885, 0.895), smoothstep(0.0, 0.7, s.off_shore));
    ground *= mix(vec3(1.022, 1.014, 0.996), CLOUD_SHADOW, shade) * mix(vec3(1.0), vec3(1.03, 0.985, 0.945), warmth_behind_front(ground_at(p, s.height).xy));
    sea *= mix(vec3(1.0), CLOUD_SHADOW, 0.8 * shade);
    float away_from_edges_of_hills = smoothstep(32.0, 20.0, fwidth(s.height) * iResolution.y);
    if (s.land * away_from_edges_of_hills > 0.0) ground = mix(ground, FRESH_INK, away_from_edges_of_hills * ink_of_lines(p, s.height));
    return min(mix(sea, ground, s.land), 1.0);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y, uv = fragCoord / iResolution.xy;
    vec4 seen = texture(iChannel0, uv);
    Surface s = Surface(seen.r * seen.r, seen.g, smoothstep(0.495, 0.505, seen.b), clamp(1.0 - 2.0 * seen.b, 0.0, 1.0), seen.a * HIGHEST);
    vec3 dark = vec3(0.0), light = vec3(0.0);
    if (iLight < 1.0) {
        vec2 place = ground_at(p, s.height).xy;
        dark = night(s, p, place.y, light_of_front(place), texture(iChannel2, uv).rgb);
    }
    if (iLight > 0.0) light = day(s, p, texture(iChannel2, uv).a);
    fragColor = vec4(mix(dark, light, iLight) + (hash(ivec2(fragCoord)) - 0.5) * 1.5 / 255.0, 1.0);
}
