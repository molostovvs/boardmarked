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
    float value[VALUES_OF_A_COLOR], light_value[VALUES_OF_A_COLOR];
    bool has_light_value;
    double min, max;
};

struct scene_info {
    char id[64], dir[PATH_MAX];
    double fps, scale, loop;
    int param_count;
    struct param params[MAX_PARAMS];
    bool mark_loops;
};

bool scene_find(const char *id_or_absolute_path, struct scene_info *info, char *error, size_t size);
char **scene_list(void);
bool scene_is_shipped(const struct scene_info *info);

float *param_value_in_theme(struct param *p, bool light);

struct scene {
    bool needs_previous_frames;
    bool out_of_memory;
    bool still_passes_are_old;
};

struct moment {
    double seconds, step;
    double fps;
    int64_t frame;
    double light;
    bool only_buffers;
};

struct scene *scene_open(const struct scene_info *info, char *error, size_t size);
void scene_configure(struct scene *s, const struct scene_info *info);
void scene_start(struct scene *s, struct output *o);
void scene_stop(struct scene *s);
void scene_draw(struct scene *s, uint32_t image, const struct moment *m);
void scene_close(struct scene *s);
