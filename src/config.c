#include "config.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct reader { char *error; size_t size; };

static bool fail(struct reader *r, int line, const char *format, ...) {
    int n = snprintf(r->error, r->size, "line %d: ", line);
    va_list args;
    va_start(args, format);
    if (n < (int)r->size) vsnprintf(r->error + n, r->size - n, format, args);
    va_end(args);
    return false;
}

static bool is_number(toml_datum_t v, double min, double max) {
    double n = v.type == TOML_INT64 ? (double)v.u.int64 : v.u.fp64;
    return (v.type == TOML_INT64 || v.type == TOML_FP64) && n >= min && n <= max;
}

static double number(toml_datum_t v, double missing) {
    return v.type == TOML_INT64 ? (double)v.u.int64 : v.type == TOML_FP64 ? v.u.fp64 : missing;
}

static bool is_id(toml_datum_t v) {
    size_t n = v.type == TOML_STRING ? v.u.str.len : 0;
    return n && n < sizeof ((struct scene_info *)0)->id && strspn(v.u.s, "abcdefghijklmnopqrstuvwxyz0123456789-") == n;
}

enum { NOT_A_TIME = -1, NOT_A_PAUSE = -1, NOT_A_THEME = -1 };

static double seconds(toml_datum_t v) {
    if (v.type != TOML_STRING) return NOT_A_TIME;
    size_t digits = strspn(v.u.s, "0123456789");
    const char *unit = v.u.s + digits;
    double n = atof(v.u.s);
    if (!strcmp(v.u.s, "0")) return 0;
    if (!digits || digits > 9 || strlen(unit) != 1) return NOT_A_TIME;
    return *unit == 's' ? n : *unit == 'm' ? n * 60 : *unit == 'h' ? n * 3600 : NOT_A_TIME;
}

static const char *const pauses[] = {[PAUSE_COVERED] = "covered", [PAUSE_FULLSCREEN] = "fullscreen", [PAUSE_NEVER] = "never"};

static int pause_mode(toml_datum_t v) {
    for (int i = 0; v.type == TOML_STRING && i < 3; i++)
        if (!strcmp(v.u.s, pauses[i])) return i;
    return NOT_A_PAUSE;
}

static bool check_scenes(struct reader *r, toml_datum_t v) {
    if (is_id(v) || (v.type == TOML_STRING && *v.u.s == '/')) return true;
    if (v.type != TOML_ARRAY || !v.u.arr.size)
        return fail(r, v.lineno, "scene must be a scene id, a list of ids, \"all\" or an absolute path");
    for (int i = 0; i < v.u.arr.size; i++)
        if (!is_id(v.u.arr.elem[i])) return fail(r, v.u.arr.elem[i].lineno, "a list of scenes can only hold scene ids");
    return true;
}

static const char *const themes[] = {[THEME_AUTO] = "auto", [THEME_DARK] = "dark", [THEME_LIGHT] = "light"};

static int theme(toml_datum_t v) {
    for (int i = 0; v.type == TOML_STRING && i < 3; i++)
        if (!strcmp(v.u.s, themes[i])) return i;
    return NOT_A_THEME;
}

static bool is_shared_by_monitors(const char *key) {
    static const char *const keys[] = {"scene", "every", "shuffle", "fps", "pause"};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (!strcmp(key, keys[i])) return true;
    return false;
}

static bool check_shared(struct reader *r, const char *key, toml_datum_t v) {
    if (!strcmp(key, "scene")) return check_scenes(r, v);
    if (!strcmp(key, "every"))
        return seconds(v) != NOT_A_TIME || fail(r, v.lineno, "every must be a number with s, m or h, as \"90s\", or \"0\"");
    if (!strcmp(key, "shuffle")) return v.type == TOML_BOOLEAN || fail(r, v.lineno, "shuffle must be true or false");
    if (!strcmp(key, "fps")) return is_number(v, 0, 240) || fail(r, v.lineno, "fps must be a number from 0 to 240");
    return pause_mode(v) != NOT_A_PAUSE || fail(r, v.lineno, "pause must be \"covered\", \"fullscreen\" or \"never\"");
}

static bool unknown_key(struct reader *r, const char *key, toml_datum_t v) { return fail(r, v.lineno, "unknown key \"%s\"", key); }

static bool check_monitor(struct reader *r, const char *name, toml_datum_t table) {
    if (table.type != TOML_TABLE) return fail(r, table.lineno, "outputs.%s must be a table", name);
    for (int i = 0; i < table.u.tab.size; i++) {
        const char *key = table.u.tab.key[i];
        toml_datum_t v = table.u.tab.value[i];
        if (is_shared_by_monitors(key)) {
            if (!check_shared(r, key, v)) return false;
        } else if (strcmp(key, "enabled")) return unknown_key(r, key, v);
        else if (v.type != TOML_BOOLEAN) return fail(r, v.lineno, "enabled must be true or false");
    }
    return true;
}

static bool read_param(struct reader *r, const struct param *p, toml_datum_t v, float to[VALUES_OF_A_COLOR]) {
    if (p->type == PARAM_BOOL) {
        if (v.type != TOML_BOOLEAN) return fail(r, v.lineno, "%s must be true or false", p->name);
        to[0] = v.u.boolean;
    } else if (p->type == PARAM_COLOR) {
        if (v.type != TOML_STRING || v.u.str.len != 7 || *v.u.s != '#' || strspn(v.u.s + 1, "0123456789abcdefABCDEF") != 6)
            return fail(r, v.lineno, "%s must be a color as \"#7aa2f7\"", p->name);
        long rgb = strtol(v.u.s + 1, NULL, 16);
        for (int i = 0; i < 3; i++) to[i] = (rgb >> (16 - 8 * i) & 255) / 255.0f;
    } else {
        if (!is_number(v, p->min, p->max) || (p->type == PARAM_INT && v.type != TOML_INT64))
            return fail(r, v.lineno, "%s must be a %snumber from %.7g to %.7g", p->name, p->type == PARAM_INT ? "whole " : "", p->min, p->max);
        to[0] = number(v, 0);
    }
    return true;
}

static toml_datum_t scene_table(const struct config *c, const char *id) {
    return toml_get(toml_get(c->checked_toml.toptab, "scenes"), id);
}

static bool override_param(struct reader *r, struct scene_info *info, const char *name, toml_datum_t v, bool light) {
    int i = 0;
    while (i < info->param_count && strcmp(info->params[i].name, name)) i++;
    if (i == info->param_count) return fail(r, v.lineno, "scene \"%s\" has no parameter \"%s\"", info->id, name);
    struct param *p = &info->params[i];
    if (light && !p->has_light_value) return fail(r, v.lineno, "%s of scene \"%s\" has one value for both themes, which stands in params", name, info->id);
    return read_param(r, p, v, param_value_in_theme(p, light));
}

bool config_scene(const struct config *c, struct scene_info *info, char *error, size_t size) {
    struct reader first = {error, size}, later = {NULL, 0};
    bool ok = true;
    toml_datum_t table = scene_table(c, info->id), params[] = {toml_get(table, "params"), toml_get(table, "light_params")};
    info->scale = number(toml_get(table, "scale"), info->scale);
    for (int light = 0; light < 2; light++)
        for (int i = 0; params[light].type && i < params[light].u.tab.size; i++)
            ok &= override_param(ok ? &first : &later, info, params[light].u.tab.key[i], params[light].u.tab.value[i], light);
    return ok;
}

static bool check_scene(struct reader *r, const char *id, toml_datum_t table) {
    if (table.type != TOML_TABLE) return fail(r, table.lineno, "scenes.%s must be a table", id);
    for (int i = 0; i < table.u.tab.size; i++) {
        const char *key = table.u.tab.key[i];
        toml_datum_t v = table.u.tab.value[i];
        bool fps = !strcmp(key, "fps"), speed = !strcmp(key, "speed"), scale = !strcmp(key, "scale");
        double min = scale ? 0.1 : 0, max = fps ? 240 : speed ? 16 : 1;
        if (fps || speed || scale) {
            if (!is_number(v, min, max)) return fail(r, v.lineno, "%s must be a number from %g to %g", key, min, max);
        } else if (strcmp(key, "params") && strcmp(key, "light_params")) return unknown_key(r, key, v);
        else if (v.type != TOML_TABLE) return fail(r, v.lineno, "%s must be a table", key);
    }
    return true;
}

static bool check(struct reader *r, const struct config *c) {
    toml_datum_t top = c->checked_toml.toptab;
    for (int i = 0; i < top.u.tab.size; i++) {
        const char *key = top.u.tab.key[i];
        toml_datum_t v = top.u.tab.value[i];
        if (is_shared_by_monitors(key)) {
            if (!check_shared(r, key, v)) return false;
            continue;
        }
        if (!strcmp(key, "theme")) {
            if (theme(v) == NOT_A_THEME) return fail(r, v.lineno, "theme must be \"auto\", \"dark\" or \"light\"");
            continue;
        }
        bool outputs = !strcmp(key, "outputs");
        if (!outputs && strcmp(key, "scenes")) return unknown_key(r, key, v);
        if (v.type != TOML_TABLE) return fail(r, v.lineno, "%s must be a table", key);
        for (int k = 0; k < v.u.tab.size; k++)
            if (outputs ? !check_monitor(r, v.u.tab.key[k], v.u.tab.value[k]) : !check_scene(r, v.u.tab.key[k], v.u.tab.value[k])) return false;
    }
    return true;
}

bool config_parse(struct config *c, const char *text, char *error, size_t size) {
    struct reader r = {error, size};
    struct config new = {toml_parse(text, strlen(text))};
    bool ok = new.checked_toml.ok;
    if (ok) ok = check(&r, &new);
    else {
        int line = 1, start = 0;
        sscanf(new.checked_toml.errmsg, "(line %d) %n", &line, &start);
        new.checked_toml.errmsg[strcspn(new.checked_toml.errmsg, "\n")] = 0;
        fail(&r, line, "%s", new.checked_toml.errmsg + start);
    }
    if (ok) *c = new; else config_free(&new);
    return ok;
}

void config_free(struct config *c) { toml_free(c->checked_toml); }

static toml_datum_t monitor_value(const struct config *c, const char *monitor, const char *key) {
    toml_datum_t v = toml_get(toml_get(toml_get(c->checked_toml.toptab, "outputs"), monitor), key);
    return v.type ? v : toml_get(c->checked_toml.toptab, key);
}

enum theme config_theme(const struct config *c) {
    toml_datum_t v = toml_get(c->checked_toml.toptab, "theme");
    return v.type ? theme(v) : THEME_AUTO;
}

struct monitor_settings config_monitor(const struct config *c, const char *monitor) {
    toml_datum_t enabled = monitor_value(c, monitor, "enabled"), shuffle = monitor_value(c, monitor, "shuffle"),
                 every = monitor_value(c, monitor, "every"), pause = monitor_value(c, monitor, "pause"),
                 scene = monitor_value(c, monitor, "scene");
    struct monitor_settings s = {
        .enabled = enabled.type ? enabled.u.boolean : true,
        .shuffle = shuffle.type && shuffle.u.boolean,
        .every = every.type ? seconds(every) : 30 * 60,
        .pause = pause.type ? pause_mode(pause) : PAUSE_COVERED,
    };
    if (scene.type == TOML_STRING && !strcmp(scene.u.s, "all")) {
        s.scenes = scene_list();
        return s;
    }
    int n = scene.type == TOML_ARRAY ? scene.u.arr.size : 1;
    s.scenes = calloc(n + 1, sizeof *s.scenes);
    for (int i = 0; i < n; i++)
        s.scenes[i] = strdup(scene.type == TOML_ARRAY ? scene.u.arr.elem[i].u.s : scene.type ? scene.u.s : "terrain");
    return s;
}

double config_fps(const struct config *c, const char *monitor, const struct scene_info *declared) {
    toml_datum_t own = toml_get(toml_get(toml_get(c->checked_toml.toptab, "outputs"), monitor), "fps"),
                 scene = toml_get(scene_table(c, declared->id), "fps");
    return number(own, number(scene, number(toml_get(c->checked_toml.toptab, "fps"), declared->fps)));
}

double config_speed(const struct config *c, const char *scene) { return number(toml_get(scene_table(c, scene), "speed"), 1); }
