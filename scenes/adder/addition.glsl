const int STEPS_UP = 30, STEPS = 2 * STEPS_UP;
const int WAVES = 4;
const uvec2 FIRST = uvec2(0x9D80882Du, 0xA773ECB6u), SECOND = uvec2(0x7A43CB75u, 0x14C466D0u);

struct Addition { uvec2 a; uvec2 b; uvec2 generate; uvec2 propagate; uvec2 sum; };

uvec2 plus(uvec2 a, uvec2 b) {
    uint carry;
    uint low = uaddCarry(a.x, b.x, carry);
    return uvec2(low, a.y + b.y + carry);
}

uvec2 shifted(uvec2 a, int by) {
    if (by >= 32) return uvec2(0u, a.x << (by - 32));
    return uvec2(a.x << by, (a.y << by) | (a.x >> (32 - by)));
}

bool bit_of(uvec2 a, int bit) { return ((bit < 32 ? a.x >> bit : a.y >> (bit - 32)) & 1u) == 1u; }

Addition addition_of_step(int step) {
    bool down = step >= STEPS_UP;
    int first = down ? STEPS - step : step;
    uvec2 a = FIRST, b = SECOND;
    for (int i = 0; i < first; i++) {
        uvec2 next = plus(a, b);
        a = b;
        b = next;
    }
    Addition result;
    result.a = down ? b : a;
    result.b = down ? a : b;
    uvec2 second = down ? ~result.b : result.b;
    result.propagate = result.a ^ second;
    result.generate = result.a & second;
    if (down) result.generate.x |= result.propagate.x & 1u;
    return result;
}

void combine(inout Addition addition, int span) {
    addition.generate |= addition.propagate & shifted(addition.generate, span);
    addition.propagate &= shifted(addition.propagate, span);
}

Addition addition_after(int step, int levels) {
    Addition addition = addition_of_step(step);
    for (int level = 0; level < levels; level++) combine(addition, 1 << level);
    return addition;
}

uvec2 sum_of(int step) {
    Addition start = addition_of_step(step);
    uvec2 carries = shifted(addition_after(step, LEVELS).generate, 1);
    if (step >= STEPS_UP) carries.x |= 1u;
    return start.propagate ^ carries;
}

int additions_started() { return int(iTime / SECONDS_OF_ADDITION); }
int step_before(int waves) { return (additions_started() + STEPS - waves) % STEPS; }
