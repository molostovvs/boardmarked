// The passes of a shader scene (docs/scenes.md), read and checked by library.c, compiled and drawn by the shader engine.
#pragma once
#include "scene.h"

enum { MAX_PASSES = 16, CHANNELS = 4, BUFFERS = 4, SCREEN = BUFFERS };   // targets 0 to 3 are the buffers a to d
enum buffer_format { RGBA16F, RGBA32F, RGBA8 };
enum topology { TRIANGLE_STRIP, TRIANGLES, LINES, POINTS };
enum blend { BLEND_NONE, BLEND_ADD, BLEND_ALPHA };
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
    char vert[128], frag[128];         // file names in the directory of the scene; without `vert` the pass fills the target
    enum buffer_format format;
    float scale;
    enum topology topology;
    int vertices, instances;
    int instances_param;               // the index of the parameter that replaces `instances`, or -1
    enum blend blend;
    struct channel channel[CHANNELS];
};

struct passes {
    char common[128];
    int count;
    struct pass pass[MAX_PASSES];
};

// Reads the passes of a scene that scene_find returned.
bool scene_passes(const struct scene_info *info, struct passes *passes, char *error, size_t size);
