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

struct id {
    uint32_t pointee, zero;
    const uint32_t *constant_definition, *label_definition;
    uint32_t stores_and_unknown_uses;
    uint32_t short_loop_passes;
    uint32_t variable_behind_pointer;
    const uint32_t *first_parameter;
    bool goes_into_fract;
};

static uint32_t op(const uint32_t *w) { return *w & 0xffff; }
static const uint32_t *next(const uint32_t *w) { return w + (*w >> 16); }
static float as_float(uint32_t v) { float f; memcpy(&f, &v, 4); return f; }

static uint32_t passes_of_short_counting_loop(const struct id *ids, const uint32_t *store_before_loop, const uint32_t *merge) {
    const uint32_t *label = next(next(merge)), *load = next(label), *test = next(load), *step = ids[merge[2]].label_definition;
    if (op(next(merge)) != OpBranch || op(load) != OpLoad || op(next(test)) != OpBranchConditional || !step || op(store_before_loop) != OpStore) return 0;
    const uint32_t *again = next(step), *add = next(again), *store = next(add);
    uint32_t i = store_before_loop[1];
    if (load[3] != i || ids[i].stores_and_unknown_uses != 2 || op(again) != OpLoad || again[3] != i || op(store) != OpStore || store[1] != i ||
        op(add) < OpIAdd || op(add) > OpFSub || store[2] != add[2] || add[3] != again[2] || *test >> 16 != 5 || test[3] != load[2]) return 0;
    const uint32_t *first = ids[store_before_loop[2]].constant_definition, *end = ids[test[4]].constant_definition, *by = ids[add[4]].constant_definition;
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
        bool wraps_around = whole != (int32_t)whole;
        if (wraps_around) return 0;
    }
    return 0;
}

static bool is_arithmetic(const uint32_t *w) {
    return op(w) == OpFNegate || op(w) == OpFAdd || op(w) == OpFSub || op(w) == OpFMul || op(w) == OpFDiv || (op(w) >= OpFRem && op(w) <= OpDot);
}

static bool result_depends_on_operands(const uint32_t *w) {
    uint32_t o = op(w);
    return o == OpExtInst || o == OpFunctionCall || o == OpLoad || o == OpAccessChain || (o >= OpVectorExtractDynamic && o <= OpCopyObject) ||
           (o >= OpConvertFToU && o <= OpDot) || o == OpSelect || o == OpPhi;
}

static bool mark(struct id *ids, uint32_t bound, uint32_t id) {
    if (id >= bound || ids[id].goes_into_fract) return false;
    return ids[id].goes_into_fract = true;
}

static void mark_values_going_into_fract(struct id *ids, uint32_t bound, const uint32_t *code, const uint32_t *end) {
    const uint32_t **list = malloc((end - code) * sizeof *list);
    size_t n = 0;
    for (const uint32_t *w = code + 5; w < end; w = next(w)) {
        list[n++] = w;
        if (op(w) == OpFunction) ids[w[2]].first_parameter = next(w);
        if (op(w) == OpAccessChain) ids[w[2]].variable_behind_pointer = ids[w[3]].variable_behind_pointer ? ids[w[3]].variable_behind_pointer : w[3];
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t i = n; i--;) {
            const uint32_t *w = list[i];
            if (op(w) == OpExtInst && w[4] == FRACT) changed |= mark(ids, bound, w[5]);
            if (op(w) == OpFMod && ids[w[4]].constant_definition && as_float(ids[w[4]].constant_definition[3]) == 1) changed |= mark(ids, bound, w[3]);
            if (op(w) == OpStore && ids[ids[w[1]].variable_behind_pointer ? ids[w[1]].variable_behind_pointer : w[1]].goes_into_fract) changed |= mark(ids, bound, w[2]);
            for (uint32_t k = 3; result_depends_on_operands(w) && ids[w[2]].goes_into_fract && k < *w >> 16; k++) {
                uint32_t id_or_number = w[k];
                changed |= mark(ids, bound, id_or_number);
            }
            if (op(w) != OpFunctionCall) continue;
            const uint32_t *p = ids[w[3]].first_parameter;
            for (uint32_t k = 4; k < *w >> 16; k++, p = next(p)) {
                if (ids[p[2]].goes_into_fract) changed |= mark(ids, bound, w[k]);
                if (ids[w[k]].goes_into_fract) changed |= mark(ids, bound, p[2]);
            }
        }
        uint32_t function = 0;
        for (size_t i = 0; i < n; i++) {
            if (op(list[i]) == OpFunction) function = list[i][2];
            if (op(list[i]) == OpReturnValue && ids[function].goes_into_fract) changed |= mark(ids, bound, list[i][1]);
        }
    }
    free(list);
}

struct writer { uint32_t *to, bound; };

static size_t words_to_define_zero_of(struct id *type, struct writer *w) {
    if (type->zero) return 0;
    type->zero = w->bound++;
    return 3;
}

#define PUT(w, op, ...) put(w, (uint32_t[]){op, __VA_ARGS__}, sizeof((uint32_t[]){op, __VA_ARGS__}) / 4)
static void put(struct writer *w, const uint32_t *words, uint32_t n) {
    memcpy(w->to, words, n * 4);
    *w->to |= n << 16;
    w->to += n;
}

static uint32_t add_to_loop_counter(struct writer *w, uint32_t type, uint32_t counter, uint32_t amount) {
    uint32_t old = w->bound++, sum = w->bound++;
    PUT(w, OpLoad, type, old, counter);
    PUT(w, OpIAdd, type, sum, old, amount);
    PUT(w, OpStore, counter, sum);
    return sum;
}

uint32_t *patch_spirv(const uint32_t *code, size_t words, size_t *patched_bytes) {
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
        case OpConstant: if (*w >> 16 == 4) ids[w[2]].constant_definition = w; break;
        case OpLabel: ids[w[1]].label_definition = w; break;
        case OpStore: ids[w[1]].stores_and_unknown_uses++; break;
        case OpAccessChain: ids[w[3]].stores_and_unknown_uses += 3; break;
        case OpFunctionCall: for (uint32_t i = 4; i < *w >> 16; i++) ids[w[i]].stores_and_unknown_uses += 3; break;
        case OpVariable:
            if (w[2] == counter) uint_type = ids[w[1]].pointee;
            if (w[3] != STORAGE_FUNCTION || *w >> 16 != 4) break;
            added += 1 + words_to_define_zero_of(&ids[ids[w[1]].pointee], &out);
            break;
        case OpFunction: returns = w[1]; break;
        case OpUnreachable: if (returns != void_type) added += 1 + words_to_define_zero_of(&ids[returns], &out); break;
        case OpLoopMerge: added += 40; break;
        default: if (is_arithmetic(w)) added += 3;
        }

    mark_values_going_into_fract(ids, code[3], code, end);

    uint32_t amounts[SHORT_LOOP + 1] = {0};
    const uint32_t *store = code + 5, *loop_branch = code + 5, *loop_label = code + 5;
    for (const uint32_t *w = code + 5; w < end; w = next(w)) {
        uint32_t n = op(w) == OpLoopMerge ? passes_of_short_counting_loop(ids, store, w) : 0;
        if (n) {
            ids[loop_label[1]].short_loop_passes = n;
            if (!amounts[n]) { amounts[n] = out.bound++; added += 4; }
        }
        store = loop_branch;
        loop_branch = loop_label;
        loop_label = w;
    }

    uint32_t *result = out.to = malloc((words + added) * 4), one = out.bound++, limit = out.bound++;
    bool new_bool = !bool_type, constants = false, decorated = false;
    if (new_bool) bool_type = out.bound++;
    memcpy(out.to, code, 20);
    out.to += 5;
    for (const uint32_t *w = code + 5, *label = NULL; w < end; w = next(w)) {
        if (!decorated && (op(w) == OpDecorate || op(w) == OpTypeVoid)) {
            decorated = true;
            for (const uint32_t *v = w; v < end; v = next(v)) if (is_arithmetic(v) && ids[v[2]].goes_into_fract) PUT(&out, OpDecorate, v[2], NO_CONTRACTION);
        }
        if (op(w) == OpFunction && !constants) {
            constants = true;
            for (uint32_t t = 0; t < code[3]; t++) if (ids[t].zero) PUT(&out, OpConstantNull, t, ids[t].zero);
            if (new_bool) PUT(&out, OpTypeBool, bool_type);
            PUT(&out, OpConstant, uint_type, one, 1);
            PUT(&out, OpConstant, uint_type, limit, LOOP_LIMIT);
            for (uint32_t n = 1; n <= SHORT_LOOP; n++) if (amounts[n]) PUT(&out, OpConstant, uint_type, amounts[n], n);
        }
        if (op(w) == OpLabel) label = w;
        if (op(w) == OpFunction) returns = w[1];
        if (op(w) == OpUnreachable) {
            if (returns == void_type) put(&out, (uint32_t[]){OpReturn}, 1);
            else PUT(&out, OpReturnValue, ids[returns].zero);
            continue;
        }
        if (op(w) == OpVariable && w[3] == STORAGE_FUNCTION && *w >> 16 == 4) {
            PUT(&out, OpVariable, w[1], w[2], w[3], ids[ids[w[1]].pointee].zero);
            continue;
        }
        bool enters_short_loop = op(w) == OpBranch && op(next(w)) == OpLabel && next(w)[1] == w[1] && ids[w[1]].short_loop_passes;
        if (enters_short_loop)
            add_to_loop_counter(&out, uint_type, counter, amounts[ids[w[1]].short_loop_passes]);
        if (op(w) == OpLoopMerge && op(next(w)) == OpBranch && !ids[label[1]].short_loop_passes) {
            uint32_t sum = add_to_loop_counter(&out, uint_type, counter, one), over = out.bound++, leave = w[1];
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
    *patched_bytes = (out.to - result) * 4;
    return result;
}
