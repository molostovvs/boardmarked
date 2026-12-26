#include "passes.h"
#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <tomlc17.h>
#include <unistd.h>

enum { LARGEST_INT_EXACT_IN_FLOAT = 1 << 24, MAX_VERTICES = 1 << 20, MOST_BYTES_OF_A_DESCRIPTION = 1 << 20 };

struct reader { const struct scene_info *info; char *error; size_t size; };

static bool fail(struct reader *r, int line, const char *format, ...) {
    int n = snprintf(r->error, r->size, "%s/scene.toml:%d: ", r->info->id, line);
    va_list args;
    va_start(args, format);
    if (n < (int)r->size) vsnprintf(r->error + n, r->size - n, format, args);
    va_end(args);
    return false;
}

static bool only_keys(struct reader *r, toml_datum_t table, const char *const *keys) {
    for (int i = 0; i < table.u.tab.size; i++) {
        const char *const *k = keys;
        while (*k && strcmp(*k, table.u.tab.key[i])) k++;
        if (!*k) return fail(r, table.u.tab.value[i].lineno, "unknown key \"%s\"", table.u.tab.key[i]);
    }
    return true;
}

static bool override_string(struct reader *r, toml_datum_t table, const char *key, char *to, size_t size) {
    toml_datum_t v = toml_get(table, key);
    if (v.type == TOML_UNKNOWN) return true;
    if (v.type != TOML_STRING) return fail(r, v.lineno, "%s must be a string", key);
    if (to && (size_t)snprintf(to, size, "%s", v.u.s) >= size) return fail(r, v.lineno, "%s is too long", key);
    return true;
}

static bool is_number(toml_datum_t v) { return v.type == TOML_INT64 || v.type == TOML_FP64; }
static double number(toml_datum_t v) { return v.type == TOML_INT64 ? (double)v.u.int64 : v.u.fp64; }

static bool override_number(struct reader *r, toml_datum_t table, const char *key, double min, double max, double *to) {
    toml_datum_t v = toml_get(table, key);
    if (v.type == TOML_UNKNOWN) return true;
    if (!is_number(v) || !(number(v) >= min && number(v) <= max))
        return fail(r, v.lineno, "%s must be a number from %.10g to %.10g", key, min, max);
    *to = number(v);
    return true;
}

static bool override_bool(struct reader *r, toml_datum_t table, const char *key, bool *to) {
    toml_datum_t v = toml_get(table, key);
    if (v.type == TOML_UNKNOWN) return true;
    if (v.type != TOML_BOOLEAN) return fail(r, v.lineno, "%s must be true or false", key);
    *to = v.u.boolean;
    return true;
}

static bool get_count(struct reader *r, toml_datum_t v, const char *key, int *to) {
    if (v.type != TOML_INT64 || v.u.int64 < 1 || v.u.int64 > MAX_VERTICES)
        return fail(r, v.lineno, "%s must be a whole number from 1 to %d", key, MAX_VERTICES);
    *to = v.u.int64;
    return true;
}

static bool override_choice(struct reader *r, toml_datum_t table, const char *key, const char *const *names, int *to) {
    toml_datum_t v = toml_get(table, key);
    if (v.type == TOML_UNKNOWN) return true;
    char list[256] = "";
    for (int i = 0; names[i]; i++) {
        if (v.type == TOML_STRING && !strcmp(v.u.s, names[i])) { *to = i; return true; }
        size_t n = strlen(list);
        snprintf(list + n, sizeof list - n, "%s\"%s\"", i ? ", " : "", names[i]);
    }
    return fail(r, v.lineno, "%s must be one of %s", key, list);
}

static bool check_file(struct reader *r, int line, const char *name) {
    char path[PATH_MAX + 256];
    if (*name == '/' || !strncmp(name, "../", 3) || strstr(name, "/../"))
        return fail(r, line, "\"%s\" must be a file inside of the scene directory", name);
    snprintf(path, sizeof path, "%s/%s", r->info->dir, name);
    struct stat st;
    return (!stat(path, &st) && S_ISREG(st.st_mode)) || fail(r, line, "there is no file \"%s\"", name);
}

static bool override_file(struct reader *r, toml_datum_t table, const char *key, char *to, size_t size) {
    return override_string(r, table, key, to, size) && (!*to || check_file(r, toml_get(table, key).lineno, to));
}

float *param_value_in_theme(struct param *p, bool light) { return light && p->has_light_value ? p->light_value : p->value; }

static bool read_param_value(struct reader *r, const struct param *p, toml_datum_t table, const char *key, float to[VALUES_OF_A_COLOR]) {
    toml_datum_t v = toml_get(table, key);
    if (p->type == PARAM_BOOL) {
        if (v.type != TOML_BOOLEAN) return fail(r, v.lineno, "%s must be true or false", key);
        to[0] = v.u.boolean;
        return true;
    }
    if (p->type == PARAM_COLOR) {
        if (v.type != TOML_STRING || strlen(v.u.s) != 7 || *v.u.s != '#' || strspn(v.u.s + 1, "0123456789abcdefABCDEF") != 6)
            return fail(r, v.lineno, "%s must be a color as \"#7aa2f7\"", key);
        long rgb = strtol(v.u.s + 1, NULL, 16);
        for (int i = 0; i < 3; i++) to[i] = (rgb >> (16 - 8 * i) & 255) / 255.0f;
        return true;
    }
    double value = 0;
    if (!override_number(r, table, key, p->min, p->max, &value)) return false;
    to[0] = value;
    return true;
}

static bool read_param(struct reader *r, const char *name, toml_datum_t table, struct param *p) {
    static const char *const keys[] = {"type", "default", "light", "label", "min", "max", NULL};
    static const char *const types[] = {"float", "int", "bool", "color", NULL};
    if (table.type != TOML_TABLE) return fail(r, table.lineno, "params.%s must be a table", name);
    size_t length = strlen(name);
    if (length >= sizeof p->name || strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789_") != length || strstr(name, "__"))
        return fail(r, table.lineno, "the parameter name \"%s\" must have at most %zu lowercase letters, digits and single \"_\"", name, sizeof p->name - 1);
    strcpy(p->name, name);
    int type = -1;
    if (!only_keys(r, table, keys) || !override_choice(r, table, "type", types, &type) || !override_string(r, table, "label", NULL, 0)) return false;
    if (type < 0) return fail(r, table.lineno, "params.%s has no type", name);
    p->type = type;
    toml_datum_t v = toml_get(table, "default"), light = toml_get(table, "light"), min = toml_get(table, "min"), max = toml_get(table, "max");
    if (v.type == TOML_UNKNOWN) return fail(r, table.lineno, "params.%s has no default", name);
    if (type == PARAM_BOOL || type == PARAM_COLOR) {
        toml_datum_t limit = min.type ? min : max;
        if (limit.type) return fail(r, limit.lineno, "a %s has no min and max", types[type]);
    }
    double limit = type == PARAM_INT ? LARGEST_INT_EXACT_IN_FLOAT : 1e30;
    toml_datum_t all[] = {v, light, min, max};
    for (int i = 0; type == PARAM_INT && i < 4; i++)
        if (all[i].type && all[i].type != TOML_INT64) return fail(r, all[i].lineno, "an int needs whole numbers");
    p->min = -limit;
    p->max = limit;
    if (!override_number(r, table, "min", -limit, limit, &p->min) || !override_number(r, table, "max", p->min, limit, &p->max)) return false;
    p->has_light_value = light.type;
    return read_param_value(r, p, table, "default", p->value) && (!p->has_light_value || read_param_value(r, p, table, "light", p->light_value));
}

static bool read_channel(struct reader *r, toml_datum_t v, struct channel *c) {
    static const char *const keys[] = {"source", "filter", "wrap", NULL};
    static const char *const filters[] = {"linear", "nearest", "mipmap", NULL}, *const wraps[] = {"clamp", "repeat", NULL};
    toml_datum_t source = v.type == TOML_TABLE ? toml_get(v, "source") : v;
    if (v.type == TOML_TABLE && !only_keys(r, v, keys)) return false;
    if (source.type != TOML_STRING) return fail(r, v.lineno, "a channel must be a buffer from \"a\" to \"d\", an image file or \"\"");
    int filter = LINEAR, wrap = -1;
    if (v.type == TOML_TABLE && (!override_choice(r, v, "filter", filters, &filter) || !override_choice(r, v, "wrap", wraps, &wrap))) return false;
    c->filter = filter;
    const char *s = source.u.s;
    if (!*s) return true;
    if (s[1] == 0 && *s >= 'a' && *s < 'a' + BUFFERS) {
        c->kind = BUFFER;
        c->buffer = *s - 'a';
    } else {
        c->kind = PICTURE;
        c->wrap = REPEAT;
        if (strlen(s) >= sizeof c->file) return fail(r, source.lineno, "the file name is too long");
        strcpy(c->file, s);
        if (!check_file(r, source.lineno, s)) return false;
    }
    if (wrap >= 0) c->wrap = wrap;
    return true;
}

static bool read_instances(struct reader *r, toml_datum_t v, struct pass *p) {
    if (v.type != TOML_STRING) return get_count(r, v, "instances", &p->instances);
    for (int i = 0; i < r->info->param_count; i++) {
        const struct param *q = &r->info->params[i];
        if (strcmp(q->name, v.u.s) || q->type != PARAM_INT) continue;
        if (q->min < 0 || (double)q->max * p->vertices > MAX_VERTICES)
            return fail(r, v.lineno, "the parameter \"%s\" needs a min of at least 0, and its max times the vertices may not exceed %d", q->name, MAX_VERTICES);
        p->instances_param = i;
        return true;
    }
    return fail(r, v.lineno, "there is no int parameter \"%s\"", v.u.s);
}

static bool read_pass(struct reader *r, toml_datum_t table, struct passes *all) {
    static const char *const keys[] = {"target", "vert", "frag", "format", "scale", "still", "topology", "vertices", "instances", "blend", "cull", "channels", NULL};
    static const char *const targets[] = {"a", "b", "c", "d", NULL}, *const formats[] = {"rgba16f", "rgba32f", "rgba8", NULL};
    static const char *const topologies[] = {"triangle-strip", "triangles", "lines", "points", NULL}, *const blends[] = {"none", "add", "alpha", "over", NULL};
    static const char *const culls[] = {"none", "back", "front", NULL};
    static const char *const geometry[] = {"topology", "vertices", "instances", "cull", NULL};
    if (table.type != TOML_TABLE) return fail(r, table.lineno, "pass must be a [[pass]] table");
    if (all->count == MAX_PASSES) return fail(r, table.lineno, "more than %d passes", MAX_PASSES);
    struct pass *p = &all->pass[all->count], *before = all->count ? p - 1 : NULL;
    *p = (struct pass){.target = SCREEN, .scale = 1, .instances = 1, .instances_param = NO_PARAM};
    if (!only_keys(r, table, keys) || !override_choice(r, table, "target", targets, &p->target) ||
        !override_file(r, table, "vert", p->vert_file, sizeof p->vert_file) || !override_file(r, table, "frag", p->frag_file, sizeof p->frag_file)) return false;
    if (!*p->frag_file) return fail(r, table.lineno, "the pass has no frag");
    bool follows = before && before->target == p->target;
    if (follows) { p->format = before->format; p->scale = before->scale; p->still = before->still; }
    for (int i = 0; i < all->count && !follows; i++)
        if (all->pass[i].target == p->target) return fail(r, table.lineno, "passes with the same target must follow each other");

    int format = p->format, topology = p->topology, blend = p->blend, cull = p->cull;
    double scale = p->scale;
    bool still = p->still;
    if (!override_choice(r, table, "format", formats, &format) || !override_choice(r, table, "topology", topologies, &topology) ||
        !override_choice(r, table, "blend", blends, &blend) || !override_choice(r, table, "cull", culls, &cull) || !override_number(r, table, "scale", 0.01, 1, &scale) || !override_bool(r, table, "still", &still)) return false;
    toml_datum_t t;
    if (p->target == SCREEN && ((t = toml_get(table, "format")).type || (t = toml_get(table, "scale")).type || (t = toml_get(table, "still")).type))
        return fail(r, t.lineno, "format, scale and still are for passes that draw to a buffer; the scale of the whole scene is a key at the top");
    if (follows && (format != (int)p->format || (float)scale != p->scale || still != p->still))
        return fail(r, table.lineno, "passes with the same target must have the same format, scale and still");
    p->format = format;
    p->scale = scale;
    p->still = still;
    p->topology = topology;
    p->blend = blend;
    p->cull = cull;

    if (*p->vert_file) {
        t = toml_get(table, "vertices");
        if (!t.type) return fail(r, table.lineno, "a pass with vert needs vertices");
        if (!get_count(r, t, "vertices", &p->vertices)) return false;
        t = toml_get(table, "instances");
        if (t.type && !read_instances(r, t, p)) return false;
        if ((int64_t)p->vertices * p->instances > MAX_VERTICES) return fail(r, table.lineno, "more than %d vertices", MAX_VERTICES);
    } else
        for (int i = 0; geometry[i]; i++)
            if ((t = toml_get(table, geometry[i])).type) return fail(r, t.lineno, "%s needs a pass with vert", geometry[i]);

    t = toml_get(table, "channels");
    if (t.type && (t.type != TOML_ARRAY || t.u.arr.size > CHANNELS)) return fail(r, t.lineno, "channels must be a list of at most %d", CHANNELS);
    for (int i = 0; t.type && i < t.u.arr.size; i++)
        if (!read_channel(r, t.u.arr.elem[i], &p->channel[i])) return false;
    all->count++;
    return true;
}

static bool read_passes(struct reader *r, toml_datum_t top, struct passes *all) {
    memset(all, 0, sizeof *all);
    toml_datum_t list = toml_get(top, "pass"), frag = toml_get(top, "frag");
    if (list.type && frag.type) return fail(r, frag.lineno, "use either frag or [[pass]]");
    if (!override_file(r, top, "common", all->common, sizeof all->common)) return false;
    if (frag.type) {
        struct pass *p = &all->pass[all->count++];
        *p = (struct pass){.target = SCREEN, .scale = 1, .instances = 1, .instances_param = NO_PARAM};
        return override_file(r, top, "frag", p->frag_file, sizeof p->frag_file) && (*p->frag_file || fail(r, frag.lineno, "frag is empty"));
    }
    if (!list.type) return fail(r, 1, "the scene has no frag and no [[pass]]");
    if (list.type != TOML_ARRAY) return fail(r, list.lineno, "pass must be a [[pass]] table");
    for (int i = 0; i < list.u.arr.size; i++)
        if (!read_pass(r, list.u.arr.elem[i], all)) return false;

    bool drawn[BUFFERS + 1] = {0}, still[BUFFERS + 1] = {0};
    int last_pass[BUFFERS + 1];
    for (int i = 0; i < all->count; i++) {
        int target = all->pass[i].target;
        drawn[target] = true;
        still[target] = all->pass[i].still;
        last_pass[target] = i;
    }
    if (!drawn[SCREEN]) return fail(r, list.lineno, "no pass draws to the screen: leave out the target of the last one");
    for (int i = 0; i < all->count; i++)
        for (int k = 0; k < CHANNELS; k++) {
            const struct channel *c = &all->pass[i].channel[k];
            if (c->kind != BUFFER) continue;
            int line = toml_get(list.u.arr.elem[i], "channels").lineno;
            char name = 'a' + c->buffer;
            if (!drawn[c->buffer]) return fail(r, line, "no pass draws to buffer \"%c\"", name);
            if (all->pass[i].still && !still[c->buffer]) return fail(r, line, "buffer \"%c\" changes in every frame, and a still pass cannot read it", name);
            if (still[c->buffer] && i <= last_pass[c->buffer]) return fail(r, line, "only later passes can read the still buffer \"%c\"", name);
        }
    return true;
}

static bool read_info(struct reader *r, toml_datum_t top, struct scene_info *info, struct passes *passes) {
    static const char *const keys[] = {"name", "description", "author", "license", "source", "tags", "fps", "scale", "loop",
                                       "common", "frag", "params", "pass", NULL};
    if (!only_keys(r, top, keys)) return false;
    for (int i = 0; i < 5; i++)
        if (!override_string(r, top, keys[i], NULL, 0)) return false;
    toml_datum_t tags = toml_get(top, "tags"), params = toml_get(top, "params");
    if (tags.type && tags.type != TOML_ARRAY) return fail(r, tags.lineno, "tags must be a list of strings");
    for (int i = 0; tags.type && i < tags.u.arr.size; i++)
        if (tags.u.arr.elem[i].type != TOML_STRING) return fail(r, tags.lineno, "tags must be a list of strings");

    info->fps = 30;
    info->scale = 1;
    info->loop = 14400;
    info->param_count = 0;
    if (!override_number(r, top, "fps", 0, 240, &info->fps) || !override_number(r, top, "scale", 0.1, 1, &info->scale) ||
        !override_number(r, top, "loop", 0.1, 1e6, &info->loop)) return false;
    if (params.type && params.type != TOML_TABLE) return fail(r, params.lineno, "params must be a table");
    if (params.type && params.u.tab.size > MAX_PARAMS) return fail(r, params.lineno, "more than %d parameters", MAX_PARAMS);
    for (int i = 0; params.type && i < params.u.tab.size; i++) {
        struct param *p = &info->params[info->param_count++];
        memset(p, 0, sizeof *p);
        if (!read_param(r, params.u.tab.key[i], params.u.tab.value[i], p)) return false;
    }
    return read_passes(r, top, passes);
}

static bool read_scene(struct scene_info *info, struct passes *passes, char *error, size_t size) {
    struct reader r = {info, error, size};
    char path[PATH_MAX + 16];
    snprintf(path, sizeof path, "%s/scene.toml", info->dir);
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size > MOST_BYTES_OF_A_DESCRIPTION || access(path, R_OK)) {
        snprintf(error, size, "%s: cannot read %s, or it is larger than %d MiB", info->id, path, MOST_BYTES_OF_A_DESCRIPTION >> 20);
        return false;
    }
    toml_result_t toml = toml_parse_file_ex(path);
    bool ok = toml.ok;
    if (ok) ok = read_info(&r, toml.toptab, info, passes);
    else {
        int line = 1, start = 0;
        sscanf(toml.errmsg, "(line %d) %n", &line, &start);
        toml.errmsg[strcspn(toml.errmsg, "\n")] = 0;
        fail(&r, line, "%s", toml.errmsg + start);
    }
    toml_free(toml);
    return ok;
}

bool scene_passes(const struct scene_info *info, struct passes *passes, char *error, size_t size) {
    struct scene_info copy = *info;
    return read_scene(&copy, passes, error, size);
}

static bool is_dir(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

static bool find_scenes_beside_the_program(char dir[PATH_MAX]) {
    char program[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", program, sizeof program - 1);
    if (n <= 0) return false;
    program[n] = 0;
    for (int i = 0; i < 2; i++) {
        char *slash = strrchr(program, '/');
        if (!slash) return false;
        *slash = 0;
    }
    return snprintf(dir, PATH_MAX, "%s/share/boardmarked/scenes", program) < PATH_MAX && is_dir(dir);
}

static void scene_dirs(char own[PATH_MAX], char shipped[PATH_MAX]) {
    const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME"), *build = getenv("BOARDMARKED_DATA");
    if (data && *data) snprintf(own, PATH_MAX, "%s/boardmarked/scenes", data);
    else snprintf(own, PATH_MAX, "%s/.local/share/boardmarked/scenes", home ? home : "");
    if (!build && find_scenes_beside_the_program(shipped)) return;
    snprintf(shipped, PATH_MAX, "%s/scenes", build ? build : DATA_DIR);
}

static bool join(char to[PATH_MAX], const char *dir, const char *name) {
    return snprintf(to, PATH_MAX, "%s/%s", dir, name) < PATH_MAX;
}

bool scene_is_shipped(const struct scene_info *info) {
    char own[PATH_MAX], shipped[PATH_MAX], path[PATH_MAX], real_dir[PATH_MAX], real_path[PATH_MAX];
    scene_dirs(own, shipped);
    return join(path, shipped, info->id) && realpath(info->dir, real_dir) && realpath(path, real_path) && !strcmp(real_dir, real_path);
}

static int by_id(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

char **scene_list(void) {
    char dirs[2][PATH_MAX], scene[PATH_MAX], file[PATH_MAX], **ids = calloc(1, sizeof *ids);
    size_t n = 0;
    scene_dirs(dirs[0], dirs[1]);
    for (int i = 0; i < 2; i++) {
        DIR *d = opendir(dirs[i]);
        for (struct dirent *e; d && (e = readdir(d));) {
            if (*e->d_name == '.' || !join(scene, dirs[i], e->d_name) || !join(file, scene, "scene.toml") || access(file, R_OK)) continue;
            size_t k = 0;
            while (k < n && strcmp(ids[k], e->d_name)) k++;
            if (k < n) continue;
            ids = realloc(ids, (n + 2) * sizeof *ids);
            ids[n++] = strdup(e->d_name);
            ids[n] = NULL;
        }
        if (d) closedir(d);
    }
    qsort(ids, n, sizeof *ids, by_id);
    return ids;
}

bool scene_find(const char *name, struct scene_info *info, char *error, size_t size) {
    memset(info, 0, sizeof *info);
    const char *id = name;
    size_t length = strlen(name);
    if (*name == '/') {
        while (length > 1 && name[length - 1] == '/') length--;
        while (length && name[length - 1] != '/') length--;
        id = name + length;
        length = strcspn(id, "/");
    }
    if (!length || length >= sizeof info->id || strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-") != length) {
        snprintf(error, size, "\"%s\" is not the name of a scene: use at most %zu lowercase letters, digits and \"-\"", name, sizeof info->id - 1);
        return false;
    }
    memcpy(info->id, id, length);

    if (*name == '/') {
        if (snprintf(info->dir, sizeof info->dir, "%.*s", (int)(id - name + length), name) >= (int)sizeof info->dir || !is_dir(info->dir)) {
            snprintf(error, size, "there is no directory %s", name);
            return false;
        }
    } else {
        char own[PATH_MAX], shipped[PATH_MAX];
        scene_dirs(own, shipped);
        if ((!join(info->dir, own, info->id) || !is_dir(info->dir)) && (!join(info->dir, shipped, info->id) || !is_dir(info->dir))) {
            snprintf(error, size, "there is no scene \"%s\": looked in %s and %s", info->id, own, shipped);
            if (!join(info->dir, own, info->id)) *info->dir = 0;
            return false;
        }
    }
    struct passes passes;
    return read_scene(info, &passes, error, size);
}
