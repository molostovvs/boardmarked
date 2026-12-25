#pragma once
#include <stddef.h>
#include <stdint.h>

// Makes a shader from `glslc -O0` safe to run: every local variable without a value starts at 0, as in WebGL, and one
// pixel or vertex goes through its loops at most about 65536 times, so that no shader can hang the GPU. The shader has a
// global `uint bm_loops`. The caller frees the result; `size` is in bytes.
uint32_t *patch_spirv(const uint32_t *code, size_t words, size_t *size);
