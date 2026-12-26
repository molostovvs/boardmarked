const int OCTAVES = 5;
const float CELLS_IN_A_UNIT = 0.95, HEIGHT_OF_CLOUDS = 0.55;
const int CELLS_PASSED_IN_A_LOOP[OCTAVES] = int[](42, 87, 180, 372, 768);
const mat2 WIND_BLOWS_ALONG_X = mat2(0.966, -0.259, 0.259, 0.966);

float cloud_noise(vec2 p, int period) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    int west = (cell.x + 2 * period) % period, east = (west + 1) % period;
    return mix(mix(hash(ivec2(west, cell.y)), hash(ivec2(east, cell.y)), f.x), mix(hash(ivec2(west, cell.y + 1)), hash(ivec2(east, cell.y + 1)), f.x), f.y);
}

float cloud_over(vec2 place) {
    vec2 q = WIND_BLOWS_ALONG_X * place * CELLS_IN_A_UNIT;
    float gone = iTime / (FLOOD_SECONDS * float(FLOODS)), sum = 0.0, strength = 0.5;
    for (int i = 0; i < OCTAVES; i++) {
        int cells = CELLS_PASSED_IN_A_LOOP[i];
        sum += strength * cloud_noise(vec2(q.x - float(cells) * gone, q.y + 40.0), cells);
        q *= 2.0;
        strength *= 0.5;
    }
    return sum / (1.0 - strength * 2.0);
}

void mainImage(out vec4 shade, in vec2 fragCoord) {
    float height = texture(iChannel0, fragCoord / iResolution.xy).a * HIGHEST;
    vec2 place = ground_at((2.0 * fragCoord - iResolution.xy) / iResolution.y, height).xy;
    shade = vec4(0.0, 0.0, 0.0, cloud_over(place + MOON.xy / MOON.z * (HEIGHT_OF_CLOUDS - height)));
}
