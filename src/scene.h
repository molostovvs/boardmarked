#pragma once
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct output;

enum { MAX_PARAMS = 16, VALUES_OF_A_COLOR = 3 };
enum { MARK_R = 253, MARK_G = 3, MARK_B = 251 };
enum param_type { PARAM_FLOAT, PARAM_INT, PARAM_BOOL, PARAM_COLOR };
struct param {
    char name[32];
    enum param_type type;
    float value[VALUES_OF_A_COLOR];
    double min, max;
};

struct scene_info {
    char id[64], dir[PATH_MAX], engine[16];
    double fps, scale, loop;
    int param_count;
    struct param params[MAX_PARAMS];
    bool mark_loops;
};

bool scene_find(const char *id_or_absolute_path, struct scene_info *info, char *error, size_t size);
char **scene_list(void);
bool scene_is_shipped(const struct scene_info *info);

struct scene {
    const struct scene_type *type;
    bool needs_previous_frames;
    bool out_of_memory;
};

struct moment {
    double seconds, step;
    double fps;
    int64_t frame;
};

struct scene_type {
    const char *engine;
    struct scene *(*open)(const struct scene_info *info, char *error, size_t size);
    void (*configure)(struct scene *s, const struct scene_info *info);
    void (*start)(struct scene *s, struct output *o);
    void (*stop)(struct scene *s);
    void (*frame)(struct scene *s, uint32_t image, const struct moment *m);
    void (*close)(struct scene *s);
};

extern const struct scene_type terrain_scene, shader_scene;
