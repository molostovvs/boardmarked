layout(location = 0) out vec4 cloud;

const int CELLS_BLOWN_PAST = 24, OCTAVES = 6, ENOUGH_LOOPS_TO_BE_POSITIVE = 100;

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float noise(vec2 p, int cells_in_loop, int seed) {
    vec2 f = fract(p);
    ivec2 cell = ivec2(floor(p));
    int left = (cell.x + ENOUGH_LOOPS_TO_BE_POSITIVE * cells_in_loop) % cells_in_loop, right = (left + 1) % cells_in_loop;
    f = f * f * (3.0 - 2.0 * f);
    float below = mix(hash(ivec2(left, cell.y + seed)), hash(ivec2(right, cell.y + seed)), f.x);
    float above = mix(hash(ivec2(left, cell.y + 1 + seed)), hash(ivec2(right, cell.y + 1 + seed)), f.x);
    return mix(below, above, f.y);
}

void main() {
    vec2 p = (2.0 * gl_FragCoord.xy - iResolution.xy) / iResolution.y;
    float up = max((p.y - HORIZON) / FOCAL_LENGTH, 0.0);
    vec2 place = vec2(p.x / FOCAL_LENGTH, 1.0) / (up + 0.11);
    place = vec2(0.55 * place.x + 0.22 * place.y, place.y - 0.25 * place.x);
    float drift = iTime / LOOP_SECONDS * float(CELLS_BLOWN_PAST);
    float sum = 0.0, strength = 0.5;
    int cells = CELLS_BLOWN_PAST;
    vec2 q = vec2(place.x + drift, place.y);
    for (int i = 0; i < OCTAVES; i++) {
        sum += strength * noise(q, cells, 100 * i);
        q = vec2(q.x * 2.0, q.y * 2.0 + 0.7 * sum);
        cells *= 2;
        strength *= 0.52;
    }
    cloud = vec4(smoothstep(0.40, 0.85, sum));
}
