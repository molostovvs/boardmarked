#pragma once
#include "passes.h"

struct shader {
    unsigned char cache_key[16];
    uint32_t *code;
    size_t code_bytes;
    bool reads_channel[CHANNELS];
};
struct shaders { struct shader vert[MAX_PASSES], frag[MAX_PASSES]; };

bool compile_shaders(const struct scene_info *info, const struct passes *passes, bool ignore_cache, struct shaders *out, char *error, size_t size);
void free_shaders(struct shaders *s);

bool pack_shaders(const struct shaders *s, const char *path);
