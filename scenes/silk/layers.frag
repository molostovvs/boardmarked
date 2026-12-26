layout(location = 0) out vec4 numbers;

const int MOST_SOURCES = 32;

float number_after(Layer layer, int wire) {
    int comparisons = layer.step + 1;
    if (comparisons == layer.merge) return number_in(iChannel0, layer.merge, wire);

    float candidates[MOST_SOURCES];
    int whole = 1 << layer.merge, count = 1 << comparisons;
    for (int path = 0; path < count; path++) {
        int source = (path & 1) == 1 ? wire ^ (whole - 1) : wire;
        for (int comparison = 1; comparison < comparisons; comparison++)
            if (((path >> comparison) & 1) == 1) source ^= whole >> (comparison + 1);
        candidates[path] = number_in(iChannel0, layer.merge - 1, source);
    }
    for (int comparison = 0; comparison < comparisons; comparison++) {
        bool keeps_smaller = (wire & (whole >> (comparison + 1))) == 0;
        count >>= 1;
        for (int i = 0; i < count; i++) {
            float one = candidates[2 * i], other = candidates[2 * i + 1];
            candidates[i] = keeps_smaller ? min(one, other) : max(one, other);
        }
    }
    return candidates[0];
}

float width_of(Layer layer) { return 0.62 + 0.30 * pow(float(layer.block), 0.55); }

vec4 span_of_layer(int number) {
    float before = 0.0, all = 0.0, own = width_of(layer_at(number));
    for (int i = 0; i < layers(); i++) {
        float width = width_of(layer_at(i));
        if (i < number) before += width;
        all += width;
    }
    return vec4(mix(vec2(NETWORK_START), vec2(NETWORK_END), vec2(before, before + own) / all), 0.0, 0.0);
}

void main() {
    ivec2 place = ivec2(gl_FragCoord.xy);
    int first_number = (place.y * int(iResolution.x) + place.x) * NUMBERS_IN_TEXEL;
    int row = first_number / threads();
    if (row > layers()) {
        numbers = span_of_layer(min((first_number - (layers() + 1) * threads()) / NUMBERS_IN_TEXEL, layers() - 1));
        return;
    }
    for (int i = 0; i < NUMBERS_IN_TEXEL; i++) {
        int wire = first_number % threads() + i;
        numbers[i] = row == 0 ? number_in(iChannel0, 0, wire) : number_after(layer_at(row - 1), wire);
    }
}
