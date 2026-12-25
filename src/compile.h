// Turns the shader files of a scene into SPIR-V, with glslc as a separate process and a cache on disk.
#pragma once
#include "passes.h"

struct shader {
    unsigned char key[16];         // of the complete source and everything else that decides about the code
    uint32_t *code;
    size_t size;                   // in bytes
    bool reads[CHANNELS];          // iChannel0 to iChannel3 appear in the source
};
struct shaders { struct shader vert[MAX_PASSES], frag[MAX_PASSES]; };

// `fresh` compiles everything again. `error` gets a line for each error, as `orbits/image.frag:12: message`.
bool compile_shaders(const struct scene_info *info, const struct passes *passes, bool fresh, struct shaders *out, char *error, size_t size);
void free_shaders(struct shaders *s);

// Writes the file shaders.bin that a scene can carry in its directory to need no glslc.
bool pack_shaders(const struct shaders *s, const char *path);
