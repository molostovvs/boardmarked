#pragma once
#include <stddef.h>
#include <stdint.h>

enum { LOOP_LIMIT = 1 << 16 };

// Makes a shader from `glslc -O0` safe to run: every local variable without a value starts at 0, as in WebGL, and one
// pixel or vertex goes through its loops at most about LOOP_LIMIT times, so that no shader can hang the GPU. The shader counts
// in its global `uint bm_loops`. What goes into a fract() is computed with the same rounding everywhere: otherwise the driver
// may round hash(i + 1.0) in one pixel and hash(i) in the next one differently, and noise gets seams. The caller frees the
// result; `size` is in bytes.
uint32_t *patch_spirv(const uint32_t *code, size_t words, size_t *size);
