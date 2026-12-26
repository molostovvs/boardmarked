const float PI = 3.1415927;
const int TOKENS = 102;
const float SECONDS_OF_A_TOKEN = 8.0;
const int COLUMNS_AHEAD = 12;
const int LABELED_COLUMNS = 4;
const float PLACE_OF_NOW = 0.43;
const float EM_IN_UNITS = 0.25, FAN_IN_UNITS = 3.5, HIGHEST_UNIT = 0.136;
const float UNIT_OF_A_PIXEL_LINE = 190.0;
const vec2 READABLE_EM_PIXELS = vec2(14.0, 20.0);
const float LARGEST_HEIGHT = 2.0;
const float WIDTH_STEPS_OF_AN_EM = 40.0;
const float ROOM_BESIDE_A_WORD = 0.22;
const vec3 PAPER = vec3(0.966, 0.953, 0.925);
const vec3 NIGHT = vec3(0.036, 0.041, 0.056);

struct Label { vec2 heights, sizes; float width; int word, column; };

int token_now() { return int(iTime / SECONDS_OF_A_TOKEN) % TOKENS; }
float part_of_token() { return fract(iTime / SECONDS_OF_A_TOKEN); }
int earlier_token(int tokens_ago) { return (token_now() - tokens_ago + 2 * TOKENS) % TOKENS; }

float column_width() {
    float aspect = iResolution.x / iResolution.y;
    return iResolution.x / clamp(6.0 + 4.9 * aspect, 7.5, 19.0);
}

float unit_of_height() { return min(column_width(), HIGHEST_UNIT * iResolution.y); }
float em() { return unit_of_height() * EM_IN_UNITS; }
float line_width() { return max(unit_of_height() / UNIT_OF_A_PIXEL_LINE, 0.5); }
float choice_at(float part) { return smoothstep(0.32, 0.92, part); }
float choice() { return choice_at(part_of_token()); }
float widening(float columns) { return 1.0 - exp(-pow(max(columns, 0.0) / 2.1, 1.05)); }
float label_fades_in(int column) { return smoothstep(float(LABELED_COLUMNS), float(LABELED_COLUMNS) - 0.7, float(column) - part_of_token()); }
bool is_chosen(Label label) { return label.column == 1 && label.sizes.y > 0.99; }

float presence(Label label, float size) {
    if (label.column == 0) return 1.0;
    float readable = smoothstep(READABLE_EM_PIXELS.x, READABLE_EM_PIXELS.y, em());
    float shown = smoothstep(0.2, 0.55, size) * label_fades_in(label.column) * readable;
    if (is_chosen(label)) return mix(shown * param_words, 1.0, choice());
    return shown * param_words * (label.column == 1 ? smoothstep(0.50, 0.24, part_of_token()) : 1.0);
}

float line_takes_over() { return smoothstep(0.90, 1.0, part_of_token()); }
vec3 fresh_thread() { return mix(param_color, mix(vec3(1.0, 0.95, 0.86), param_color * 0.8, iLight), 0.35); }
vec2 now() { return vec2(PLACE_OF_NOW, 0.5) * iResolution.xy; }

float height_from(vec2 bytes) {
    return ((bytes.x * 255.0 * 256.0 + bytes.y * 255.0) / 32767.5 - 1.0) * LARGEST_HEIGHT;
}

Label label_from(sampler2D table, int token, int number) {
    vec4 heights = texelFetch(table, ivec2(3 * number, token), 0);
    vec4 look = texelFetch(table, ivec2(3 * number + 1, token), 0);
    float column = texelFetch(table, ivec2(3 * number + 2, token), 0).x;
    return Label(vec2(height_from(heights.xy), height_from(heights.zw)), look.xy,
                 look.z * 255.0 / WIDTH_STEPS_OF_AN_EM, int(look.w * 255.0 + 0.5), int(column * 255.0 + 0.5));
}

vec2 place_ahead(float column, float height) {
    float from_now = column - part_of_token();
    return now() + vec2(from_now * column_width(), widening(from_now) * height * FAN_IN_UNITS * unit_of_height());
}

vec4 on_screen(vec2 pixel) { return vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0); }
