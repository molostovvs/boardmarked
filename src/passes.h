#pragma once
#include "scene.h"

enum { MAX_PASSES = 16, CHANNELS = 4, NO_PARAM = -1 };
enum target { BUFFER_A, BUFFER_B, BUFFER_C, BUFFER_D, SCREEN, BUFFERS = SCREEN };
enum buffer_format { RGBA16F, RGBA32F, RGBA8 };
enum topology { TRIANGLE_STRIP, TRIANGLES, LINES, POINTS };
enum cull { CULL_NONE, CULL_BACK, CULL_FRONT };
enum blend { BLEND_NONE, BLEND_ADD, BLEND_ALPHA, BLEND_OVER };
enum filter { LINEAR, NEAREST, MIPMAP };
enum wrap { CLAMP, REPEAT };
enum channel_kind { NOTHING, BUFFER, PICTURE };

struct channel {
    enum channel_kind kind;
    int buffer;
    char file[128];
    enum filter filter;
    enum wrap wrap;
};

struct pass {
    int target;
    char vert_file[128], frag_file[128];
    enum buffer_format format;
    float scale;
    bool still;
    enum topology topology;
    int vertices, instances;
    int instances_param;
    enum blend blend;
    enum cull cull;
    struct channel channel[CHANNELS];
};

struct passes {
    char common[128];
    int count;
    struct pass pass[MAX_PASSES];
};

bool scene_passes(const struct scene_info *info, struct passes *passes, char *error, size_t size);
