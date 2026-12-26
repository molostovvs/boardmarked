#include "addition.glsl"

uint value_in_last_waves(int bit, int level, bool carry) {
    uint waves = 0u;
    for (int wave = 0; wave < WAVES; wave++) {
        Addition addition = addition_after(step_before(wave), level);
        if (bit_of(carry ? addition.generate : addition.propagate, bit)) waves |= 1u << wave;
    }
    return waves;
}

float seconds_since_front(vec2 place) {
    return iTime - SECONDS_OF_ADDITION * float(additions_started()) - seconds_until_front(place);
}
