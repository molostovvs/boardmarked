#include "spirv.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SHORT_LOOP = 64, MOST_INSTRUCTIONS_OF_AN_UNROLLED_LOOP = 1 << 14, MOST_INSTRUCTIONS = 1 << 16, INSTRUCTIONS_FOR_A_NUMBER_IN_MEMORY = 4 };
static const uint64_t MOST_INSTRUCTIONS_FOR_ALL_VERTICES = 1ull << 34;

enum { OpSourceExtension = 4, OpName = 5, OpExtInstImport = 11, OpExtInst = 12, OpEntryPoint = 15, OpCapability = 17, OpTypeVoid = 19, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22,
       OpTypeVector = 23, OpTypeMatrix = 24, OpTypeArray = 28, OpTypeStruct = 30, OpTypePointer = 32, OpConstant = 43, OpConstantNull = 46, OpFunction = 54, OpFunctionEnd = 56, OpFunctionCall = 57, OpVariable = 59,
       OpLoad = 61, OpStore = 62, OpAccessChain = 65, OpDecorate = 71, OpVectorExtractDynamic = 77,
       OpCopyObject = 83, OpConvertFToU = 109, OpFNegate = 127, OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpFSub = 131, OpFMul = 133, OpFDiv = 136,
       OpFRem = 140, OpFMod = 141, OpDot = 148, OpSelect = 169, OpUGreaterThan = 172,
       OpSGreaterThan = 173, OpSGreaterThanEqual = 175, OpSLessThan = 177, OpSLessThanEqual = 179, OpFOrdLessThan = 184, OpFOrdGreaterThan = 186,
       OpFOrdLessThanEqual = 188, OpFOrdGreaterThanEqual = 190, OpPhi = 245, OpLoopMerge = 246, OpLabel = 248, OpBranch = 249, OpBranchConditional = 250,
       OpReturn = 253, OpReturnValue = 254, OpUnreachable = 255 };
enum { STORAGE_PRIVATE = 6, STORAGE_FUNCTION = 7, NO_CONTRACTION = 42, FRACT = 10, NO_LOOP_CONTROL = 0 };
enum { CapabilityShader = 1, CapabilityImageQuery = 50, CapabilityDerivativeControl = 51, CapabilityDemoteToHelperInvocation = 5379 };

struct id {
    uint32_t pointee, zero;
    uint32_t numbers_in_type;
    const uint32_t *constant_definition, *label_definition;
    uint32_t stores_and_unknown_uses;
    uint32_t short_loop_passes;
    uint32_t variable_behind_pointer;
    const uint32_t *first_parameter;
    uint32_t expanded_instructions;
    bool goes_into_fract, has_name_of_loop_counter;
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

static bool is_allowed(const uint32_t *w, char *why_not, size_t size) {
    if (op(w) == OpSourceExtension && !strcmp((const char *)(w + 1), "GL_EXT_spirv_intrinsics"))
        snprintf(why_not, size, "scenes cannot use the extension GL_EXT_spirv_intrinsics");
    else if (op(w) == OpExtInstImport && strcmp((const char *)(w + 2), "GLSL.std.450"))
        snprintf(why_not, size, "scenes cannot use the instructions of %.64s", (const char *)(w + 2));
    else if (op(w) == OpCapability && w[1] != CapabilityShader && w[1] != CapabilityImageQuery && w[1] != CapabilityDerivativeControl && w[1] != CapabilityDemoteToHelperInvocation)
        snprintf(why_not, size, "this shader needs an optional feature of graphics cards that scenes cannot use (capability %u of SPIR-V)", w[1]);
    else return true;
    return false;
}

static uint32_t at_most_too_many(uint64_t n) { return n > MOST_INSTRUCTIONS ? MOST_INSTRUCTIONS + 1 : n; }

static uint32_t numbers_in_type(const struct id *ids, const uint32_t *w) {
    if (op(w) == OpTypeBool || op(w) == OpTypeInt || op(w) == OpTypeFloat) return 1;
    if (op(w) == OpTypeVector || op(w) == OpTypeMatrix) return at_most_too_many((uint64_t)ids[w[2]].numbers_in_type * w[3]);
    if (op(w) == OpTypeArray) {
        const uint32_t *length = ids[w[3]].constant_definition;
        return length ? at_most_too_many((uint64_t)ids[w[2]].numbers_in_type * length[3]) : MOST_INSTRUCTIONS + 1;
    }
    uint32_t sum = 0;
    for (uint32_t i = 2; op(w) == OpTypeStruct && i < *w >> 16; i++) sum = at_most_too_many((uint64_t)sum + ids[w[i]].numbers_in_type);
    return sum;
}

static uint32_t instructions_for(const struct id *ids, const uint32_t *w) {
    enum { MOST_NUMBERS_OF_A_SIMPLE_TYPE = 16 };
    uint32_t numbers = op(w) == OpVariable ? ids[ids[w[1]].pointee].numbers_in_type : op(w) == OpLoad ? ids[w[1]].numbers_in_type : 0;
    return numbers <= MOST_NUMBERS_OF_A_SIMPLE_TYPE ? 1 : at_most_too_many((uint64_t)numbers * INSTRUCTIONS_FOR_A_NUMBER_IN_MEMORY);
}

static uint32_t expand_function(struct id *ids, uint32_t function, uint32_t *largest_counted_loop);

static uint32_t expand_until(struct id *ids, const uint32_t **at, uint32_t last_label, uint32_t *largest_counted_loop) {
    uint32_t n = 0, label = 0;
    const uint32_t *w = *at;
    while (n <= MOST_INSTRUCTIONS && op(w) != OpFunctionEnd && !(op(w) == OpLabel && w[1] == last_label)) {
        const uint32_t *after = next(w);
        n += instructions_for(ids, w);
        if (op(w) == OpLabel) label = w[1];
        if (op(w) == OpFunctionCall) n += expand_function(ids, w[3], largest_counted_loop);
        if (op(w) == OpLoopMerge) {
            uint32_t once = expand_until(ids, &after, w[1], largest_counted_loop), *passes = &ids[label].short_loop_passes;
            if (once * *passes > MOST_INSTRUCTIONS_OF_AN_UNROLLED_LOOP) *passes = 0;
            if (!*passes && once > *largest_counted_loop) *largest_counted_loop = once;
            n += *passes ? once * *passes : once;
        }
        w = after;
    }
    *at = w;
    return n;
}

static uint32_t expand_function(struct id *ids, uint32_t function, uint32_t *largest_counted_loop) {
    struct id *f = &ids[function];
    const uint32_t *w = f->first_parameter;
    if (!f->expanded_instructions) f->expanded_instructions = expand_until(ids, &w, 0, largest_counted_loop);
    return f->expanded_instructions;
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

uint32_t *patch_spirv(const uint32_t *code, size_t words, uint64_t vertices, size_t *patched_bytes, char *why_not, size_t size) {
    const uint32_t *end = code + words;
    struct id *ids = calloc(code[3], sizeof *ids);
    struct writer out = {NULL, code[3]};
    uint32_t main = 0, counter_in_glsl = 0, uint_type = 0, private_uint = 0, bool_type = 0, void_type = 0, returns = 0, instructions = 0, for_global_variables = 0;
    size_t added = 64;
    bool ok = true, has_loops = false;
    for (const uint32_t *w = code + 5; ok && w < end; w = next(w)) {
        ok = is_allowed(w, why_not, size);
        instructions += returns != 0;
        if (op(w) >= OpTypeBool && op(w) <= OpTypeStruct) ids[w[1]].numbers_in_type = numbers_in_type(ids, w);
        switch (op(w)) {
        case OpEntryPoint: main = w[2]; break;
        case OpName: ids[w[1]].has_name_of_loop_counter = !strcmp((const char *)(w + 2), "bm_loops"); break;
        case OpTypeVoid: void_type = w[1]; break;
        case OpTypeBool: bool_type = w[1]; break;
        case OpTypeInt: if (w[2] == 32 && !w[3]) uint_type = w[1]; break;
        case OpTypePointer:
            ids[w[1]].pointee = w[3];
            if (w[2] == STORAGE_PRIVATE && w[3] == uint_type) private_uint = w[1];
            break;
        case OpConstant: if (*w >> 16 == 4) ids[w[2]].constant_definition = w; break;
        case OpLabel: ids[w[1]].label_definition = w; break;
        case OpStore: ids[w[1]].stores_and_unknown_uses++; break;
        case OpAccessChain: ids[w[3]].stores_and_unknown_uses += 3; break;
        case OpFunctionCall: for (uint32_t i = 4; i < *w >> 16; i++) ids[w[i]].stores_and_unknown_uses += 3; break;
        case OpVariable:
            if (w[3] == STORAGE_PRIVATE) for_global_variables = at_most_too_many((uint64_t)for_global_variables + instructions_for(ids, w));
            if (private_uint && w[1] == private_uint && ids[w[2]].has_name_of_loop_counter) counter_in_glsl = w[2];
            if (w[3] != STORAGE_FUNCTION || *w >> 16 != 4) break;
            added += 1 + words_to_define_zero_of(&ids[ids[w[1]].pointee], &out);
            break;
        case OpFunction:
            returns = w[1];
            ids[w[2]].first_parameter = next(w);
            break;
        case OpUnreachable: if (returns != void_type) added += 1 + words_to_define_zero_of(&ids[returns], &out); break;
        case OpLoopMerge: has_loops = true; added += 40; break;
        default: if (is_arithmetic(w)) added += 3;
        }
    }

    const uint32_t *store = code + 5, *loop_branch = code + 5, *loop_label = code + 5;
    for (const uint32_t *w = code + 5; ok && w < end; w = next(w)) {
        if (op(w) == OpLoopMerge) ids[loop_label[1]].short_loop_passes = passes_of_short_counting_loop(ids, store, w);
        store = loop_branch;
        loop_branch = loop_label;
        loop_label = w;
    }
    uint32_t largest_counted_loop = 1;
    if (ok && (instructions > MOST_INSTRUCTIONS || (instructions = for_global_variables + expand_function(ids, main, &largest_counted_loop)) > MOST_INSTRUCTIONS)) {
        snprintf(why_not, size, "the graphics driver may need too much time and memory for this shader: it has more than %d instructions "
                 "after each call of a function is replaced by the function. Look for functions that call others many times, and for large arrays", MOST_INSTRUCTIONS);
        ok = false;
    } else if (ok && vertices * instructions > MOST_INSTRUCTIONS_FOR_ALL_VERTICES) {
        snprintf(why_not, size, "this shader is too long for %llu vertices: they would need %.0f billion instructions, and at most %.0f billion are allowed",
                 (unsigned long long)vertices, vertices * instructions * 1e-9, MOST_INSTRUCTIONS_FOR_ALL_VERTICES * 1e-9);
        ok = false;
    }
    if (!ok) {
        free(ids);
        return NULL;
    }
    uint64_t passes_for_each_vertex = vertices ? MOST_INSTRUCTIONS_FOR_ALL_VERTICES / (vertices * largest_counted_loop) : LOOP_LIMIT;
    uint32_t most_passes = passes_for_each_vertex < LOOP_LIMIT ? passes_for_each_vertex : LOOP_LIMIT;

    mark_values_going_into_fract(ids, code[3], code, end);

    uint32_t amounts[SHORT_LOOP + 1] = {0};
    for (uint32_t i = 0; i < code[3]; i++) {
        uint32_t n = ids[i].short_loop_passes;
        if (!n || amounts[n]) continue;
        amounts[n] = out.bound++;
        added += 4;
    }

    uint32_t *result = out.to = malloc((words + added) * 4), one = out.bound++, limit = out.bound++, none = out.bound++, counter = out.bound++;
    bool new_bool = !bool_type, new_uint = !uint_type, new_private_uint = !private_uint, constants = false, decorated = false;
    if (new_bool) bool_type = out.bound++;
    if (new_uint) uint_type = out.bound++;
    if (new_private_uint) private_uint = out.bound++;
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
            if (has_loops) {
                if (new_bool) PUT(&out, OpTypeBool, bool_type);
                if (new_uint) PUT(&out, OpTypeInt, uint_type, 32, 0);
                if (new_private_uint) PUT(&out, OpTypePointer, private_uint, STORAGE_PRIVATE, uint_type);
                PUT(&out, OpConstant, uint_type, one, 1);
                PUT(&out, OpConstant, uint_type, limit, most_passes);
                PUT(&out, OpConstant, uint_type, none, 0);
                PUT(&out, OpVariable, private_uint, counter, STORAGE_PRIVATE, none);
                for (uint32_t n = 1; n <= SHORT_LOOP; n++) if (amounts[n]) PUT(&out, OpConstant, uint_type, amounts[n], n);
            }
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
        if (op(w) == OpEntryPoint && has_loops) {
            uint32_t *entry = out.to;
            put(&out, w, *w >> 16);
            *out.to++ = counter;
            *entry += 1 << 16;
            continue;
        }
        if (op(w) == OpLoad && has_loops && w[3] == counter_in_glsl) {
            PUT(&out, OpLoad, w[1], w[2], counter);
            continue;
        }
        bool enters_short_loop = op(w) == OpBranch && op(next(w)) == OpLabel && next(w)[1] == w[1] && ids[w[1]].short_loop_passes;
        if (enters_short_loop)
            add_to_loop_counter(&out, uint_type, counter, amounts[ids[w[1]].short_loop_passes]);
        if (op(w) == OpLoopMerge) {
            bool counted = op(next(w)) == OpBranch && !ids[label[1]].short_loop_passes;
            uint32_t leave = w[1], sum = counted ? add_to_loop_counter(&out, uint_type, counter, one) : 0, over = counted ? out.bound++ : 0;
            if (counted) PUT(&out, OpUGreaterThan, bool_type, over, sum, limit);
            PUT(&out, OpLoopMerge, leave, w[2], NO_LOOP_CONTROL);
            if (!counted) continue;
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
