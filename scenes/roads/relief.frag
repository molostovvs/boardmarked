const mat2 NEXT_OCTAVE = mat2(1.6, 1.2, -1.2, 1.6);
const int MOST_LOOKS_DOWN = 120, SAMPLES = 2;
const vec2 SAMPLE[SAMPLES] = vec2[](vec2(-0.25, -0.25), vec2(0.25, 0.25));

float smooth_noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + ivec2(1, 0)), f.x), mix(hash(cell + ivec2(0, 1)), hash(cell + ivec2(1, 1)), f.x), f.y);
}

float octaves(vec2 q, float gain) {
    float sum = 0.0, strength = 1.0, all = 0.0;
    for (int i = 0; i < 3; i++) {
        sum += strength * smooth_noise(q);
        all += strength;
        q = NEXT_OCTAVE * q;
        strength *= gain;
    }
    return sum / all;
}

struct Ground { float height, shore; vec2 slope; };

Ground bicubic_ground(vec2 place) {
    ivec2 size = textureSize(iChannel0, 0);
    vec2 q = map_of(place) * vec2(size) - 0.5, cell = floor(q), f = q - cell;
    vec2 weight[4] = vec2[](f * (-0.5 + f * (1.0 - 0.5 * f)), 1.0 + f * f * (-2.5 + 1.5 * f), f * (0.5 + f * (2.0 - 1.5 * f)), f * f * (-0.5 + 0.5 * f));
    vec2 change[4] = vec2[](-0.5 + f * (2.0 - 1.5 * f), f * (-5.0 + 4.5 * f), 0.5 + f * (4.0 - 4.5 * f), f * (-1.0 + 1.5 * f));
    Ground sum = Ground(0.0, 0.0, vec2(0.0));
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            vec4 terrain = texelFetch(iChannel0, clamp(ivec2(cell) + ivec2(x - 1, y - 1), ivec2(0), size - 1), 0);
            float height = height_in(terrain), here = weight[x].x * weight[y].y;
            sum.height += here * height;
            sum.shore += here * terrain.b;
            sum.slope += height * vec2(change[x].x * weight[y].y, weight[x].x * change[y].y);
        }
    }
    sum.slope *= vec2(size) / LAND;
    return sum;
}

float height_at(vec2 place) { return height_in(textureLod(iChannel0, map_of(place), 0.0)); }

vec2 slope_of_rocks(vec2 place, float height) {
    const float STEP = 0.0044, ROUGHNESS = 0.0030;
    vec2 q = place * 60.0 + 40.0;
    float here = octaves(q, 0.55), east = octaves(q + vec2(60.0 * STEP, 0.0), 0.55), far = octaves(q + vec2(0.0, 60.0 * STEP), 0.55);
    return ROUGHNESS * smoothstep(0.02, 0.2, height) * vec2(east - here, far - here) / STEP;
}

float height_seen_at(vec2 p) {
    vec3 high = ground_at(p, HIGHEST), way = ground_at(p, 0.0) - high;
    float steepest_ground = 1.3 * length(way.xy), gone = 0.0;
    const float CLOSE_ENOUGH = 0.0001;
    for (int i = 0; i < MOST_LOOKS_DOWN; i++) {
        float above = HIGHEST * (1.0 - gone) - height_at(high.xy + way.xy * gone);
        if (above < CLOSE_ENOUGH) break;
        gone = min(gone + above / (HIGHEST + steepest_ground), 1.0);
    }
    return HIGHEST * (1.0 - gone);
}

float ripples(vec2 place) {
    float one = smooth_noise(mat2(0.94, 0.8, -0.34, 2.3) * place * 60.0 + 30.0), other = smooth_noise(mat2(0.94, -1.0, 0.34, 2.8) * place * 110.0 + 300.0);
    return 0.5 + 0.4 * (one + other - 1.0);
}

vec4 moonlight_sky_shore_height(vec2 p) {
    float height = height_seen_at(p);
    vec2 place = ground_at(p, height).xy;
    Ground ground = bicubic_ground(place);
    if (ground.shore < 0.5) return vec4(0.0, ripples(place), ground.shore, height / HIGHEST);
    vec3 normal = normalize(vec3(-ground.slope - slope_of_rocks(place, height), 1.0));
    vec2 light = textureLod(iChannel1, map_of(place), 0.0).rg;
    float woods = (1.0 - smoothstep(0.16, 0.30, height)) * smoothstep(0.42, 0.98, octaves(place * 60.0 + 90.0, 0.6));
    float moonlight = max(dot(normal, MOON), 0.0) * light.r * (1.0 - 0.17 * woods);
    float sky = light.g * (0.6 + 0.4 * normal.z) * (1.0 - 0.06 * woods);
    return vec4(moonlight, sky, ground.shore, height / HIGHEST);
}

void mainImage(out vec4 surface, in vec2 fragCoord) {
    vec4 sum = vec4(0.0);
    for (int i = 0; i < SAMPLES; i++) {
        vec2 at = fragCoord + SAMPLE[i];
        sum += moonlight_sky_shore_height((2.0 * at - iResolution.xy) / iResolution.y) / float(SAMPLES);
    }
    surface = vec4(sqrt(sum.r), sum.gba);
}
