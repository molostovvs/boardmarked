const float TAU = 6.2831853, LOOP_SECONDS = 720.0;
const float NETWORK_START = 0.018, NETWORK_END = 0.88;
const float FIRST_MIDDLE = 0.45, LAST_MIDDLE = 0.66, LAST_MIDDLE_IN_PORTRAIT = 0.56, FIRST_HEIGHT = 0.84, LAST_HEIGHT = 0.38;
const int NUMBERS_IN_TEXEL = 4;

int threads() { return 1 << param_doublings; }
int layers() { return param_doublings * (param_doublings + 1) / 2; }

float whole_turns(float count) { return count * iTime / LOOP_SECONDS * TAU; }

struct Layer { int merge, step, block; bool mirrors; };

Layer layer_at(int number) {
    int merge = 1;
    while (number >= merge) {
        number -= merge;
        merge++;
    }
    return Layer(merge, number, 1 << (merge - number), number == 0);
}

int texel_of(int row, int wire) { return (row * threads() + wire) / NUMBERS_IN_TEXEL; }

ivec2 place_in_table(int texel, int columns) { return ivec2(texel % columns, texel / columns); }

float number_in(sampler2D table, int row, int wire) {
    return texelFetch(table, place_in_table(texel_of(row, wire), textureSize(table, 0).x), 0)[wire % NUMBERS_IN_TEXEL];
}

bool is_portrait() { return iResolution.y > iResolution.x; }
float short_side() { return min(iResolution.x, iResolution.y); }
float cloth_length() { return max(iResolution.x, iResolution.y) / short_side(); }

vec2 on_cloth(float along, float across) {
    float bend = smoothstep(-0.05, 0.95, along);
    float middle = mix(FIRST_MIDDLE, is_portrait() ? LAST_MIDDLE_IN_PORTRAIT : LAST_MIDDLE, bend) + 0.035 * sin(TAU * along), height = mix(FIRST_HEIGHT, LAST_HEIGHT, bend);
    return vec2(along * cloth_length(), middle + (across - 0.5) * height);
}
