layout(location = 0) out vec4 numbers;

const int MOST_GROUPS = 16;

float random(int i) {
    uint x = uint(i) * 747796405u + 2891336453u;
    x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
    return float((x >> 22u) ^ x) / 4294967296.0;
}

int shuffled(int i) {
    int last = threads() - 1, half_of_bits = param_doublings / 2;
    for (int round_number = 0; round_number < 3; round_number++) {
        i = (i * 13 + 7) & last;
        i ^= i >> half_of_bits;
    }
    return i;
}

vec4 input_numbers(int group) {
    vec4 start;
    for (int i = 0; i < NUMBERS_IN_TEXEL; i++) {
        int wire = group * NUMBERS_IN_TEXEL + i;
        start[i] = (float(shuffled(wire)) + 0.9 * random(wire)) / float(threads());
    }
    return 1.0 - abs(2.0 * fract(start + iTime / LOOP_SECONDS) - 1.0);
}

vec4 sorted_in_blocks(int block, int group) {
    int groups = max(block / NUMBERS_IN_TEXEL, 1), first_group = group / groups * groups;
    vec4 unsorted[MOST_GROUPS];
    for (int i = 0; i < groups; i++) unsorted[i] = input_numbers(first_group + i);

    vec4 result = vec4(0.0);
    for (int i = 0; i < groups * NUMBERS_IN_TEXEL; i++) {
        float candidate = unsorted[i / NUMBERS_IN_TEXEL][i % NUMBERS_IN_TEXEL];
        int start_of_block = i / block * block, rank = start_of_block;
        for (int k = 0; k < groups; k++) {
            ivec4 other = k * NUMBERS_IN_TEXEL + ivec4(0, 1, 2, 3);
            vec4 in_same_block = vec4(equal(other / block * block, ivec4(start_of_block)));
            vec4 goes_first = vec4(lessThan(unsorted[k], vec4(candidate))) + vec4(equal(unsorted[k], vec4(candidate))) * vec4(lessThan(other, ivec4(i)));
            rank += int(dot(in_same_block, goes_first) + 0.5);
        }
        if (first_group + rank / NUMBERS_IN_TEXEL == group) result[rank % NUMBERS_IN_TEXEL] = candidate;
    }
    return result;
}

void main() {
    ivec2 place = ivec2(gl_FragCoord.xy);
    int texel = place.y * int(iResolution.x) + place.x, groups = threads() / NUMBERS_IN_TEXEL, merge = texel / groups;
    numbers = merge > param_doublings ? vec4(0.0) : sorted_in_blocks(1 << merge, texel % groups);
}
