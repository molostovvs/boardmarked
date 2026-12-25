#include "spirv.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum { SHORT_LOOP = 64 };

enum { OpName = 5, OpExtInst = 12, OpTypeVoid = 19, OpTypeBool = 20, OpTypePointer = 32, OpConstant = 43, OpConstantNull = 46, OpFunction = 54, OpFunctionCall = 57, OpVariable = 59,
       OpLoad = 61, OpStore = 62, OpAccessChain = 65, OpDecorate = 71, OpVectorExtractDynamic = 77,
       OpCopyObject = 83, OpConvertFToU = 109, OpFNegate = 127, OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpFSub = 131, OpFMul = 133, OpFDiv = 136,
       OpFRem = 140, OpFMod = 141, OpDot = 148, OpSelect = 169, OpUGreaterThan = 172,
       OpSGreaterThan = 173, OpSGreaterThanEqual = 175, OpSLessThan = 177, OpSLessThanEqual = 179, OpFOrdLessThan = 184, OpFOrdGreaterThan = 186,
       OpFOrdLessThanEqual = 188, OpFOrdGreaterThanEqual = 190, OpPhi = 245, OpLoopMerge = 246, OpLabel = 248, OpBranch = 249, OpBranchConditional = 250,
       OpReturn = 253, OpReturnValue = 254, OpUnreachable = 255 };
enum { STORAGE_FUNCTION = 7, NO_CONTRACTION = 42, FRACT = 10 };

// What is known about an id.
struct id {
    uint32_t pointee, null;            // of a pointer type: the type behind it; of a type: the new id of its zero
    const uint32_t *constant, *label;  // the instruction that defines it
    uint32_t stores;                   // of a variable; many when something else than a load or a store uses it
    uint32_t passes;                   // of the label of a short loop: how often it runs
    uint32_t base;                     // of a pointer into a variable: the variable
    const uint32_t *parameters;        // of a function
    bool exact;                        // its value goes into a fract()
};

static uint32_t op(const uint32_t *w) { return *w & 0xffff; }
static const uint32_t *next(const uint32_t *w) { return w + (*w >> 16); }
static float as_float(uint32_t v) { float f; memcpy(&f, &v, 4); return f; }

// How often `for (i = A; i < B; i += C)` runs, or 0 when it is another kind of loop or longer than SHORT_LOOP. `before` is
// the last store before the loop. The driver can unroll such a loop, but not when each pass through it is counted.
static uint32_t count_passes(const struct id *ids, const uint32_t *before, const uint32_t *merge) {
    const uint32_t *label = next(next(merge)), *load = next(label), *test = next(load), *step = ids[merge[2]].label;
    if (op(next(merge)) != OpBranch || op(load) != OpLoad || op(next(test)) != OpBranchConditional || !step || op(before) != OpStore) return 0;
    const uint32_t *again = next(step), *add = next(again), *store = next(add);
    uint32_t i = before[1];
    if (load[3] != i || ids[i].stores != 2 || op(again) != OpLoad || again[3] != i || op(store) != OpStore || store[1] != i ||
        op(add) < OpIAdd || op(add) > OpFSub || store[2] != add[2] || add[3] != again[2] || *test >> 16 != 5 || test[3] != load[2]) return 0;
    const uint32_t *first = ids[before[2]].constant, *end = ids[test[4]].constant, *by = ids[add[4]].constant;
    if (!first || !end || !by) return 0;
    bool real = op(add) == OpFAdd || op(add) == OpFSub, minus = op(add) == OpISub || op(add) == OpFSub;
    int64_t whole = (int32_t)first[3];
    float value = as_float(first[3]), limit = real ? as_float(end[3]) : 0;
    for (uint32_t n = 0; n <= SHORT_LOOP; n++) {
        bool goes_on;
        switch (op(test)) {
        case OpSLessThan: goes_on = whole < (int32_t)end[3]; break;
        case OpSLessThanEqual: goes_on = whole <= (int32_t)end[3]; break;
        case OpSGreaterThan: goes_on = whole > (int32_t)end[3]; break;
        case OpSGreaterThanEqual: goes_on = whole >= (int32_t)end[3]; break;
        case OpFOrdLessThan: goes_on = value < limit; break;
        case OpFOrdLessThanEqual: goes_on = value <= limit; break;
        case OpFOrdGreaterThan: goes_on = value > limit; break;
        case OpFOrdGreaterThanEqual: goes_on = value >= limit; break;
        default: return 0;
        }
        if (!goes_on) return n;
        if (real) value += minus ? -as_float(by[3]) : as_float(by[3]);
        else whole += minus ? -(int64_t)(int32_t)by[3] : (int32_t)by[3];
    }
    return 0;
}

static bool is_arithmetic(const uint32_t *w) {
    return op(w) == OpFNegate || op(w) == OpFAdd || op(w) == OpFSub || op(w) == OpFMul || op(w) == OpFDiv || (op(w) >= OpFRem && op(w) <= OpDot);
}

// Instructions with a type, a result and operands, through which a value can go.
static bool passes_on(const uint32_t *w) {
    uint32_t o = op(w);
    return o == OpExtInst || o == OpFunctionCall || o == OpLoad || o == OpAccessChain || (o >= OpVectorExtractDynamic && o <= OpCopyObject) ||
           (o >= OpConvertFToU && o <= OpDot) || o == OpSelect || o == OpPhi;
}

static bool mark(struct id *ids, uint32_t bound, uint32_t id) {
    if (id >= bound || ids[id].exact) return false;
    return ids[id].exact = true;
}

// Marks every value that can go into a fract(), across variables and functions.
static void find_exact(struct id *ids, uint32_t bound, const uint32_t *code, const uint32_t *end) {
    const uint32_t **list = malloc((end - code) * sizeof *list);
    size_t n = 0;
    for (const uint32_t *w = code + 5; w < end; w = next(w)) {
        list[n++] = w;
        if (op(w) == OpFunction) ids[w[2]].parameters = next(w);
        if (op(w) == OpAccessChain) ids[w[2]].base = ids[w[3]].base ? ids[w[3]].base : w[3];
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t i = n; i--;) {          // backwards, because operands are mostly defined before their use
            const uint32_t *w = list[i];
            if (op(w) == OpExtInst && w[4] == FRACT) changed |= mark(ids, bound, w[5]);
            if (op(w) == OpFMod && ids[w[4]].constant && as_float(ids[w[4]].constant[3]) == 1) changed |= mark(ids, bound, w[3]);
            if (op(w) == OpStore && ids[ids[w[1]].base ? ids[w[1]].base : w[1]].exact) changed |= mark(ids, bound, w[2]);
            // Some of the words are numbers and not ids. Marking the id with that number costs nothing but speed.
            if (passes_on(w) && ids[w[2]].exact) for (uint32_t k = 3; k < *w >> 16; k++) changed |= mark(ids, bound, w[k]);
            if (op(w) != OpFunctionCall) continue;
            const uint32_t *p = ids[w[3]].parameters;
            for (uint32_t k = 4; k < *w >> 16; k++, p = next(p)) {
                if (ids[p[2]].exact) changed |= mark(ids, bound, w[k]);
                if (ids[w[k]].exact) changed |= mark(ids, bound, p[2]);
            }
        }
        uint32_t function = 0;
        for (size_t i = 0; i < n; i++) {
            if (op(list[i]) == OpFunction) function = list[i][2];
            if (op(list[i]) == OpReturnValue && ids[function].exact) changed |= mark(ids, bound, list[i][1]);
        }
    }
    free(list);
}

struct writer { uint32_t *to, bound; };

// Gives the zero of a type an id. Returns how many words its definition needs.
static size_t need_null(struct id *type, struct writer *w) {
    if (type->null) return 0;
    type->null = w->bound++;
    return 3;
}

#define PUT(w, op, ...) put(w, (uint32_t[]){op, __VA_ARGS__}, sizeof((uint32_t[]){op, __VA_ARGS__}) / 4)
static void put(struct writer *w, const uint32_t *words, uint32_t n) {
    memcpy(w->to, words, n * 4);
    *w->to |= n << 16;
    w->to += n;
}

// bm_loops += amount. Returns the id of the sum.
static uint32_t count(struct writer *w, uint32_t type, uint32_t counter, uint32_t amount) {
    uint32_t old = w->bound++, sum = w->bound++;
    PUT(w, OpLoad, type, old, counter);
    PUT(w, OpIAdd, type, sum, old, amount);
    PUT(w, OpStore, counter, sum);
    return sum;
}

uint32_t *patch_spirv(const uint32_t *code, size_t words, size_t *size) {
    const uint32_t *end = code + words;
    struct id *ids = calloc(code[3], sizeof *ids);
    struct writer out = {NULL, code[3]};
    uint32_t counter = 0, uint_type = 0, bool_type = 0, void_type = 0, returns = 0;
    size_t added = 64;
    for (const uint32_t *w = code + 5; w < end; w = next(w))
        switch (op(w)) {
        case OpName: if (!strcmp((const char *)(w + 2), "bm_loops")) counter = w[1]; break;
        case OpTypeVoid: void_type = w[1]; break;
        case OpTypeBool: bool_type = w[1]; break;
        case OpTypePointer: ids[w[1]].pointee = w[3]; break;
        case OpConstant: if (*w >> 16 == 4) ids[w[2]].constant = w; break;
        case OpLabel: ids[w[1]].label = w; break;
        case OpStore: ids[w[1]].stores++; break;
        case OpAccessChain: ids[w[3]].stores += 3; break;
        case OpFunctionCall: for (uint32_t i = 4; i < *w >> 16; i++) ids[w[i]].stores += 3; break;
        case OpVariable:
            if (w[2] == counter) uint_type = ids[w[1]].pointee;
            if (w[3] != STORAGE_FUNCTION || *w >> 16 != 4) break;
            added += 1 + need_null(&ids[ids[w[1]].pointee], &out);
            break;
        case OpFunction: returns = w[1]; break;
        case OpUnreachable: if (returns != void_type) added += 1 + need_null(&ids[returns], &out); break;
        case OpLoopMerge: added += 40; break;
        default: if (is_arithmetic(w)) added += 3;
        }

    find_exact(ids, code[3], code, end);

    // The two instructions before OpLoopMerge are the label of the loop and the branch to it.
    uint32_t amounts[SHORT_LOOP + 1] = {0};
    const uint32_t *last[3] = {code + 5, code + 5, code + 5};
    for (const uint32_t *w = code + 5; w < end; w = next(w)) {
        uint32_t n = op(w) == OpLoopMerge ? count_passes(ids, last[0], w) : 0;
        if (n) {
            ids[last[2][1]].passes = n;
            if (!amounts[n]) { amounts[n] = out.bound++; added += 4; }
        }
        last[0] = last[1];
        last[1] = last[2];
        last[2] = w;
    }

    uint32_t *result = out.to = malloc((words + added) * 4), one = out.bound++, limit = out.bound++;
    bool new_bool = !bool_type, constants = false, decorated = false;
    if (new_bool) bool_type = out.bound++;
    memcpy(out.to, code, 20);
    out.to += 5;
    for (const uint32_t *w = code + 5, *label = NULL; w < end; w = next(w)) {
        if (!decorated && (op(w) == OpDecorate || op(w) == OpTypeVoid)) {
            decorated = true;
            for (const uint32_t *v = w; v < end; v = next(v)) if (is_arithmetic(v) && ids[v[2]].exact) PUT(&out, OpDecorate, v[2], NO_CONTRACTION);
        }
        if (op(w) == OpFunction && !constants) {
            constants = true;
            for (uint32_t t = 0; t < code[3]; t++) if (ids[t].null) PUT(&out, OpConstantNull, t, ids[t].null);
            if (new_bool) PUT(&out, OpTypeBool, bool_type);
            PUT(&out, OpConstant, uint_type, one, 1);
            PUT(&out, OpConstant, uint_type, limit, LOOP_LIMIT);
            for (uint32_t n = 1; n <= SHORT_LOOP; n++) if (amounts[n]) PUT(&out, OpConstant, uint_type, amounts[n], n);
        }
        if (op(w) == OpLabel) label = w;
        if (op(w) == OpFunction) returns = w[1];
        // What follows `while (true)` without a break: it can be reached now.
        if (op(w) == OpUnreachable) {
            if (returns == void_type) put(&out, (uint32_t[]){OpReturn}, 1);
            else PUT(&out, OpReturnValue, ids[returns].null);
            continue;
        }
        if (op(w) == OpVariable && w[3] == STORAGE_FUNCTION && *w >> 16 == 4) {
            PUT(&out, OpVariable, w[1], w[2], w[3], ids[ids[w[1]].pointee].null);
            continue;
        }
        // The way into a short loop; the other branch to its label comes from the end of the loop.
        if (op(w) == OpBranch && op(next(w)) == OpLabel && next(w)[1] == w[1] && ids[w[1]].passes)
            count(&out, uint_type, counter, amounts[ids[w[1]].passes]);
        if (op(w) == OpLoopMerge && op(next(w)) == OpBranch && !ids[label[1]].passes) {
            uint32_t sum = count(&out, uint_type, counter, one), over = out.bound++, leave = w[1];
            PUT(&out, OpUGreaterThan, bool_type, over, sum, limit);
            put(&out, w, *w >> 16);
            w = next(w);
            PUT(&out, OpBranchConditional, over, leave, w[1]);
            continue;
        }
        put(&out, w, *w >> 16);
    }
    result[3] = out.bound;
    free(ids);
    *size = (out.to - result) * 4;
    return result;
}
