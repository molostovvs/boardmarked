layout(location = 0) out vec4 slopes;

const int WAVES = 28;
const float SHARPNESS_OF_CRESTS = 0.176;

vec2 tile_of_waves(vec2 place, float tile, float longest, float shortest, float seed) {
    vec2 shift = vec2(0.0), slope = vec2(0.0);
    for (int pass = 0; pass < 2; pass++) {
        slope = vec2(0.0);
        vec2 next_shift = vec2(0.0);
        for (int i = 0; i < WAVES; i++) {
            float n = float(i) + 0.5;
            float size = longest * pow(shortest / longest, n / float(WAVES));
            float turn = 2.6 * (fract(n * 0.618034 + seed) - 0.5);
            turn *= 0.6 + 0.4 * abs(turn);
            vec2 direction = vec2(WIND.x * cos(turn) - WIND.y * sin(turn), WIND.x * sin(turn) + WIND.y * cos(turn));
            vec2 periods = round(direction * tile / size);
            float wave_number = TAU * length(periods) / tile;
            vec2 along = periods / max(length(periods), 1.0);
            float phase = TAU * dot(periods, place - shift) - turning(wave_number) + TAU * fract(n * 0.754878 + seed * 3.7);
            float steepness = sqrt(2.0 / float(WAVES)) * seen_as_wave_at_this_speed(wave_number);
            slope += along * steepness * cos(phase);
            next_shift += along * steepness * cos(phase + 0.25 * TAU) / (wave_number * tile);
        }
        shift = SHARPNESS_OF_CRESTS * next_shift;
    }
    return slope;
}

void main() {
    vec2 place = gl_FragCoord.xy / iResolution.xy;
    slopes = vec4(tile_of_waves(place, LONG_TILE, 9.0, 1.7, 0.13), tile_of_waves(place, SHORT_TILE, 1.7, 0.32, 0.57));
}
