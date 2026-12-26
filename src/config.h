#pragma once
#include "scene.h"
#include <tomlc17.h>

struct config { toml_result_t checked_toml; };

enum theme { THEME_AUTO, THEME_DARK, THEME_LIGHT };
enum pause { PAUSE_COVERED, PAUSE_FULLSCREEN, PAUSE_NEVER };

struct monitor_settings {
    bool enabled, shuffle;
    double every;
    enum pause pause;
    char **scenes;
};

bool config_parse(struct config *c, const char *text, char *error, size_t size);
void config_free(struct config *c);

enum theme config_theme(const struct config *c);
struct monitor_settings config_monitor(const struct config *c, const char *monitor);
double config_fps(const struct config *c, const char *monitor, const struct scene_info *declared);
double config_speed(const struct config *c, const char *scene);
bool config_scene(const struct config *c, struct scene_info *declared_then_configured, char *error, size_t size);
