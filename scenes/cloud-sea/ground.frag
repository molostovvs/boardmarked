#include "ground.glsl"

float ridged(vec2 p, int seed) { float n = 1.0 - abs(2.0 * smooth_noise(p + 31.0 * float(seed)) - 1.0); return n * n; }

float spurs(vec3 near, float size, int seed) {
    vec2 q = vec2(near.z + 0.35 * near.x * (smooth_noise(near.z / size * 0.7, seed) - 0.5), 0.33 * near.x) / size;
    return 0.60 * ridged(q * 1.1, seed) + 0.27 * ridged(q * 2.7 + 3.0, seed + 1) + 0.13 * ridged(q * 6.1 + 7.0, seed + 2);
}

float crags(vec2 p) {
    float sum = 0.0, strength = 0.5, weight = 1.0;
    for (int i = 0; i < 6; i++) {
        float n = ridged(p, i) * weight;
        sum += strength * n;
        weight = clamp(1.7 * n, 0.0, 1.0);
        strength *= 0.55;
        p = mat2(1.66, 1.18, -1.18, 1.66) * p;
    }
    return sum;
}

float couloir_below_the_saddle(vec2 place) {
    float aside = (place.x - SADDLE_DIRECTION * place.y) / 0.42;
    return exp(-aside * aside) * smoothstep(4.2, 5.0, place.y) * (1.0 - smoothstep(6.8, 8.0, place.y));
}

vec2 ground_and_gully(vec2 place, Massif m) {
    vec2 q = place / m.roughness;
    vec2 bend = 0.35 * m.roughness * (vec2(smooth_noise(q * 0.9 + 5.0), smooth_noise(q * 0.9 + 47.0)) - 0.5);
    float in_couloir = couloir_below_the_saddle(place), rough = 1.0 - 0.85 * in_couloir;
    float top = VALLEY;
    float gully = 0.0;
    for (int k = m.first; k < m.end; k++) {
        vec3 near = nearest_on_arete(place + bend, ARETE[k]);
        float spur = spurs(near, m.roughness, 10 * k);
        float height = below_arete(near.x, near.y, m.steepness) + (spur - 0.45) * 0.9 * rough * m.roughness * smoothstep(0.0, 0.7 * m.roughness, near.x) * smoothstep(0.0, 0.8, near.y);
        if (height > top) gully = spur;
        top = max(top, height);
    }
    float crag = crags(q * 1.7);
    return vec2(top - 0.10 * in_couloir + (crag - 0.4) * 0.28 * rough * m.roughness * smoothstep(-0.8, 0.1, top), 0.5 * (gully + crag));
}

float broad_ground(vec2 place) {
    float top = VALLEY;
    for (int i = 0; i < MASSIFS; i++) {
        Massif m = MASSIF[i];
        if (place.x < m.area.x || place.x > m.area.y || place.y < m.area.z || place.y > m.area.w) continue;
        for (int k = m.first; k < m.end; k++) {
            vec3 near = nearest_on_arete(place, ARETE[k]);
            top = max(top, below_arete(near.x, near.y, m.steepness));
        }
    }
    return top;
}

void mainImage(out vec4 ground, in vec2 fragCoord) {
    vec2 sheet = fragCoord / iResolution.xy * SHEETS;
    int massif = int(sheet.x) + SHEETS.x * int(sheet.y);
    ground = vec4(ground_and_gully(place_on_sheet(massif, fract(sheet)), MASSIF[massif]), broad_ground(ground_of_map(fragCoord / iResolution.xy)), 1.0);
}
