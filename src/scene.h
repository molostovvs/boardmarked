// A scene is a directory with a scene.toml (docs/scenes.md). It draws one output with the engine that the file names.
#pragma once
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct output;

enum { MAX_PARAMS = 16 };
enum { MARK_R = 253, MARK_G = 3, MARK_B = 251 };      // hardly a color that a shader draws by itself
enum param_type { PARAM_FLOAT, PARAM_INT, PARAM_BOOL, PARAM_COLOR };
struct param {
    char name[32];
    enum param_type type;
    float value[3], min, max;      // value[1] and [2] only for a color
};

// What scene.toml says to everybody. The passes are the business of the shader engine.
struct scene_info {
    char id[64], dir[PATH_MAX], engine[16];
    double fps, scale, loop;
    int param_count;
    struct param params[MAX_PARAMS];   // the defaults, until the daemon writes the values from the config into them
    bool mark_loops;                   // paint pixels whose loops had to be ended in MARK_R, G, B, for `check`
};

// Finds a scene by id or absolute path and reads its scene.toml. On an error returns false and fills `error`.
bool scene_find(const char *name, struct scene_info *info, char *error, size_t size);
// The ids of all scenes, sorted, with a NULL at the end. The caller frees the ids and the list.
char **scene_list(void);

struct scene {                     // the first member of every engine's own struct
    const struct scene_type *type;
    bool remembers;                // the picture depends on the frames before it
    bool out_of_memory;            // start could not allocate the images, and there is nothing to stop
};

struct moment {
    double seconds, step;          // animation time, and how much of it passed since the previous frame
    double fps;
    int64_t frame;
};

struct scene_type {
    const char *engine;
    // Compiles shaders and creates pipelines. Everything the author of a scene can do wrong fails here, with NULL and a
    // message with a line for each error. Runs on a thread of its own while another scene draws: it must not record or
    // submit commands.
    struct scene *(*open)(const struct scene_info *info, char *error, size_t size);
    // New parameter values for an open scene, from the next frame on.
    void (*configure)(struct scene *s, const struct scene_info *info);
    // Allocates what depends on the size of an open output and records the commands for each of its images.
    void (*start)(struct scene *s, struct output *o);
    // Frees what start allocated, except buffers that the next frame needs. The output is already closed.
    void (*stop)(struct scene *s);
    // Sets what changes between frames, before the image is submitted.
    void (*frame)(struct scene *s, uint32_t image, const struct moment *m);
    void (*close)(struct scene *s);
};

extern const struct scene_type terrain_scene, shader_scene;
