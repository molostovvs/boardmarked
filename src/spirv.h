#pragma once
#include <stddef.h>
#include <stdint.h>

enum { LOOP_LIMIT = 1 << 16 };

uint32_t *patch_spirv(const uint32_t *code, size_t words, size_t *patched_bytes);
