// The settings of the user (docs/config.md).
#pragma once
#include "scene.h"
#include <tomlc17.h>

struct config { toml_result_t toml; };          // only values that docs/config.md allows

enum pause { PAUSE_COVERED, PAUSE_FULLSCREEN, PAUSE_NEVER };

struct monitor_settings {
    bool enabled, shuffle;
    double every;                               // seconds, 0: only by hand
    enum pause pause;
    char **scenes;                              // ids or a path, NULL at the end; the caller frees all of it
};

// Reads the text of a config file. On an error returns false, fills `error` and leaves `c` alone.
bool config_parse(struct config *c, const char *text, char *error, size_t size);
void config_free(struct config *c);

struct monitor_settings config_monitor(const struct config *c, const char *monitor);
double config_fps(const struct config *c, const char *monitor, const struct scene_info *declared);
double config_speed(const struct config *c, const char *scene);
// Replaces the scale and the parameters that scene.toml declares with those of the user. Values that do not fit are an
// error with their line; the scene may have changed since config_parse.
bool config_scene(const struct config *c, struct scene_info *info, char *error, size_t size);
