const int BITS = 64, LEVELS = 6;
const float SECONDS_OF_ADDITION = 12.0;
const float SECONDS_DOWN = 10.0, SECONDS_FROM_LOWEST_TO_HIGHEST_BIT = 8.0;
const float SHADOW = 3.0;
const float TOP = 0.84, BOTTOM = -0.90;
const float LEVEL_EDGE[LEVELS + 1] = float[](0.0, 0.070, 0.155, 0.265, 0.415, 0.640, 1.0);

float aspect() { return iResolution.x / iResolution.y; }
float pixel() { return 2.0 / iResolution.y; }
float height_unit() { return iResolution.y / 1440.0; }

float x_of_bit(float bit) { return aspect() * (1.0 - 2.0 * (bit + 0.9) / (float(BITS) + 0.8)); }
float column_width() { return 2.0 * aspect() / (float(BITS) + 0.8); }
float y_of_level(int level) { return mix(TOP, BOTTOM, LEVEL_EDGE[level]); }

float seconds_until_front(vec2 place) {
    float down = (TOP - place.y) / (TOP - BOTTOM);
    float bit = (0.5 - 0.5 * place.x / aspect());
    float swell = 0.30 * sin(bit * 17.0 + 1.0) + 0.16 * sin(bit * 41.0);
    return SECONDS_DOWN * down + SECONDS_FROM_LOWEST_TO_HIGHEST_BIT * bit + 0.5 + swell;
}

float reach_of_level(int level) { return min(float(level) / 4.0, 1.0); }
