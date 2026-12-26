#define _GNU_SOURCE
#include "compile.h"
#include "spirv.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

enum { MAX_INCLUDES = 8, MAX_SOURCE = 4 << 20, CACHE_BYTES = 32 << 20 };
enum { GLSLC_MIB = 512, GLSLC_CPU_SECONDS = 10, GLSLC_SECONDS = 20, MOST_GLSLC_AT_ONCE = 4 };
enum { LONGEST_GAP_IN_DIRECTIVE = 1000 };

#define PATCH_VERSION "6"
static const char compiler_options_and_patch_version[] = "-O0 --target-env=vulkan1.3 patch " PATCH_VERSION;

struct job { struct shader *shader; const char *file; char *text; size_t length; bool vertex, needs_glslc; uint64_t vertices; pid_t pid; int64_t deadline; int in, out, err; };

static char *read_file(const char *path, size_t *size) {
    struct stat st;
    char *data = NULL;
    FILE *f = !stat(path, &st) && S_ISREG(st.st_mode) && st.st_size <= MAX_SOURCE ? fopen(path, "rb") : NULL;
    if (f && (data = malloc(st.st_size + 1))) {
        *size = fread(data, 1, st.st_size, f);
        data[*size] = 0;
    }
    if (f) fclose(f);
    return data;
}

static bool in_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

static bool has_word_outside_comments(const char *s, const char *word) {
    size_t n = strlen(word);
    while (*s) {
        if (s[0] == '/' && s[1] == '/') s += strcspn(s, "\n");
        else if (s[0] == '/' && s[1] == '*') { s = strstr(s + 2, "*/"); if (!s) return false; s += 2; }
        else if (in_word(*s)) {
            size_t length = 1;
            while (in_word(s[length])) length++;
            if (length == n && !memcmp(s, word, n)) return true;
            s += length;
        } else s++;
    }
    return false;
}

static bool defines(const char *s, const char *name) {
    size_t n = strlen(name);
    while ((s = strstr(s, "define"))) {
        s += 6;
        const char *p = s + strspn(s, " \t");
        if (p > s && !strncmp(p, name, n) && !in_word(p[n])) return true;
    }
    return false;
}

static const char *after_continued_lines(const char *s) {
    while (*s == '\\' && (s[1] == '\n' || s[1] == '\r')) s += s[1] == '\r' && s[2] == '\n' ? 3 : 2;
    return s;
}

static const char *following(const char *s) { return after_continued_lines(s + 1); }

static const char *after_spaces_and_comments(const char *s) {
    bool in_comment = false;
    for (int gap = 0; *s; gap++) {
        if (gap == LONGEST_GAP_IN_DIRECTIVE) return NULL;
        bool opens = !in_comment && *s == '/' && *following(s) == '*', closes = in_comment && *s == '*' && *following(s) == '/';
        if (!in_comment && !opens && (unsigned char)*s > ' ') break;
        if (opens || closes) {
            in_comment = opens;
            s = following(s);
        }
        s = following(s);
    }
    return s;
}

static bool may_be_directive(const char *hash, const char *name, const char *argument) {
    const char *s = following(hash);
    for (const char *const *w = (const char *const[]){name, argument, NULL}; *w; w++) {
        s = after_spaces_and_comments(s);
        if (!s) return true;
        for (const char *c = *w; *c; c++, s = following(s))
            if (*s != *c) return false;
    }
    return true;
}

static bool may_enable_all_extensions(const char *text) {
    for (const char *hash = text; (hash = strchr(hash, '#')); hash++)
        if (may_be_directive(hash, "extension", "all")) return true;
    return false;
}

static void disarm_hidden_includes(char *text) {
    for (char *hash = text; (hash = strchr(hash, '#')); hash++)
        if (may_be_directive(hash, "include", NULL)) *hash = ' ';
}

static bool write_with_includes(FILE *out, const struct scene_info *info, const char *file, int depth, char *error, size_t size) {
    char path[PATH_MAX + 256];
    size_t length;
    snprintf(path, sizeof path, "%s/%s", info->dir, file);
    char *text = read_file(path, &length);
    if (!text) {
        snprintf(error, size, "%s/%s: cannot read the file, or it is larger than %d MiB", info->id, file, MAX_SOURCE >> 20);
        return false;
    }
    if (ftell(out) + (long)length > MAX_SOURCE) {
        snprintf(error, size, "%s/%s: the shader is larger than %d MiB with all files that it includes", info->id, file, MAX_SOURCE >> 20);
        free(text);
        return false;
    }
    fprintf(out, "\n#line 1 \"%s/%s\"\n", info->id, file);
    bool ok = true;
    int line = 1;
    for (char *s = text, *end; ok && *s; s = end, line++) {
        end = s + strcspn(s, "\n");
        if (*end) end++;
        char name[128], *p = s + strspn(s, " \t");
        if (*p == '#') p += 1 + strspn(p + 1, " \t"); else p = "";
        if (!strncmp(p, "version", 7)) fputc('\n', out);
        else if (sscanf(p, "include \"%127[^\"\n]\"", name) == 1) {
            if (depth == MAX_INCLUDES || *name == '/' || strstr(name, "..")) {
                snprintf(error, size, "%s/%s:%d: %s", info->id, file, line, depth == MAX_INCLUDES
                         ? "too many files include each other" : "an include must be a file inside of the scene directory");
                ok = false;
            } else if (snprintf(path, sizeof path, "%s/%s", info->dir, name), access(path, R_OK)) {
                snprintf(error, size, "%s/%s:%d: there is no file \"%s\"", info->id, file, line, name);
                ok = false;
            } else {
                ok = write_with_includes(out, info, name, depth + 1, error, size);
                fprintf(out, "\n#line %d \"%s/%s\"\n", line + 1, info->id, file);
            }
        } else if (!strncmp(p, "include", 7) && !in_word(p[7])) {
            snprintf(error, size, "%s/%s:%d: write an include as #include \"file.glsl\"", info->id, file, line);
            ok = false;
        } else fwrite(s, 1, end - s, out);
    }
    free(text);
    return ok;
}

static void write_prelude(FILE *out, const struct scene_info *info) {
    fputs("#version 460\n"
          "#extension GL_GOOGLE_include_directive : require\n"
          "layout(push_constant, std430) uniform bm_Pass { vec3 iResolution; float bm_mark; vec3 iChannelResolution[4]; };\n"
          "layout(set = 0, binding = 0, std140) uniform bm_Frame {\n"
          "    vec4 iDate; float iTime, iTimeDelta, iFrameRate; int iFrame; float iLight;\n", out);
    static const char *const types[] = {"float", "int", "bool", "vec3"};
    for (int i = 0; i < info->param_count; i++)
        fprintf(out, "    layout(offset = %d) %s param_%s;\n", 48 + 16 * i, types[info->params[i].type], info->params[i].name);
    fputs("};\n"
          "layout(set = 0, binding = 1) uniform sampler2D iChannel0;\n"
          "layout(set = 0, binding = 2) uniform sampler2D iChannel1;\n"
          "layout(set = 0, binding = 3) uniform sampler2D iChannel2;\n"
          "layout(set = 0, binding = 4) uniform sampler2D iChannel3;\n"
          "const vec4 iMouse = vec4(0.0);\n"
          "const float iChannelTime[4] = float[4](0.0, 0.0, 0.0, 0.0);\n", out);
}

static const char *const keywords_only_in_vulkan[] = {"active", "buffer", "common", "filter", "half", "input", "output", "precise", "resource", "sample",
    "sampler", "samplerBuffer", "samplerShadow", "shared", "subpassInput", "subroutine", "texture1D", "texture3D", "textureBuffer", "textureCube"};

static void define(FILE *out, const char *user, const char *name, const char *value) {
    if (!defines(user, name)) fprintf(out, "#define %s %s\n", name, value);
}

static void write_webgl_rules(FILE *out, const char *user, const struct pass *p) {
    bool screen = p->target == SCREEN;
    fputs("const float iSampleRate = 44100.0;\n"
          "uint bm_loops = 0u;\n"
          "float bm_dot(float a, float b) { return a * b; }\n"
          "float bm_dot(vec2 a, vec2 b) { a *= b; return a.x + a.y; }\n"
          "float bm_dot(vec3 a, vec3 b) { a *= b; return a.x + a.y + a.z; }\n"
          "float bm_dot(vec4 a, vec4 b) { a *= b; return a.x + a.y + a.z + a.w; }\n"
          "vec4 bm_coord;\n", out);
    fprintf(out, "vec4 bm_finish(vec4 c) { return bm_mark > 0.0 && bm_loops > %du ? vec4(%d, %d, %d, 255) / 255.0 : %s; }\n",
            LOOP_LIMIT, MARK_R, MARK_G, MARK_B, screen || p->format == RGBA8 ? "mix(c, vec4(0.0), isnan(c))" : "c");
    define(out, user, "HW_PERFORMANCE", "1");
    define(out, user, "texture2D", "texture");
    define(out, user, "dot", "bm_dot");
    for (size_t i = 0; i < sizeof keywords_only_in_vulkan / sizeof *keywords_only_in_vulkan; i++) {
        char other[32];
        snprintf(other, sizeof other, "bm_%s", keywords_only_in_vulkan[i]);
        define(out, user, keywords_only_in_vulkan[i], other);
    }
    if (!screen) return;
    define(out, user, "gl_FragCoord", "bm_coord");
    define(out, user, "dFdy(x)", "(-dFdy(x))");
    define(out, user, "dFdyFine(x)", "(-dFdyFine(x))");
    define(out, user, "dFdyCoarse(x)", "(-dFdyCoarse(x))");
}

static bool assemble(struct job *j, const struct scene_info *info, const struct passes *all, const struct pass *p, char *error, size_t size) {
    char *user = NULL;
    size_t length;
    FILE *out = open_memstream(&user, &length);
    bool ok = (!*all->common || write_with_includes(out, info, all->common, 0, error, size)) && write_with_includes(out, info, j->file, 0, error, size);
    fclose(out);
    if (!ok) { free(user); return false; }
    disarm_hidden_includes(user);
    if (may_enable_all_extensions(user)) {
        snprintf(error, size, "%s/%s: scenes cannot use #extension all, name the extension that the shader needs", info->id, j->file);
        free(user);
        return false;
    }

    bool image = !j->vertex && has_word_outside_comments(user, "mainImage"), points = j->vertex && p->topology == POINTS;
    out = open_memstream(&j->text, &j->length);
    write_prelude(out, info);
    if (image) write_webgl_rules(out, user, p);
    if (points) fputs("#define main bm_main\n", out);
    fputs(user, out);
    fputs("\n#line 1 \"boardmarked\"\n", out);
    if (points) fputs("#undef main\nvoid main() { gl_PointSize = 1.0; bm_main(); }\n", out);
    if (image) {
        bool screen = p->target == SCREEN;
        if (screen) fputs("#undef gl_FragCoord\n", out);
        fprintf(out, "layout(location = 0) out vec4 bm_color;\nvoid main() {\n    bm_coord = gl_FragCoord;\n%s"
                     "    vec4 bm_image;\n    mainImage(bm_image, bm_coord.xy);\n    bm_color = bm_finish(bm_image);\n}\n",
                screen ? "    bm_coord.y = iResolution.y - bm_coord.y;\n" : "");
    }
    fclose(out);
    for (int i = 0; i < CHANNELS; i++) j->shader->reads_channel[i] = has_word_outside_comments(user, (char[]){'i', 'C', 'h', 'a', 'n', 'n', 'e', 'l', '0' + i, 0});
    free(user);
    return true;
}

static void fnv1a_128(unsigned __int128 *h, const void *data, size_t n) {
    const unsigned __int128 prime = ((unsigned __int128)1 << 88) + 0x13b;
    for (const unsigned char *p = data; n--; p++) *h = (*h ^ *p) * prime;
}

static unsigned __int128 fnv1a_128_start(void) { return ((unsigned __int128)0x6c62272e07bb0142 << 64) | 0x62b821756295c58d; }

static bool find_glslc(char *path, size_t size, struct stat *st) {
    const char *p = getenv("PATH");
    for (size_t n; p && *p; p += n + !!p[n]) {
        n = strcspn(p, ":");
        if ((size_t)snprintf(path, size, "%.*s/glslc", (int)n, p) < size && !access(path, X_OK) && !stat(path, st) && S_ISREG(st->st_mode)) return true;
    }
    return false;
}

static bool cache_dir(char *path, size_t size) {
    const char *cache = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");
    int n = cache && *cache ? snprintf(path, size, "%s", cache) : snprintf(path, size, "%s/.cache", home ? home : "");
    if (n + sizeof "/boardmarked/" + 40 > size) return false;
    mkdir(path, 0700);
    strcat(path, "/boardmarked");
    return !mkdir(path, 0700) || errno == EEXIST;
}

static bool take_code(struct shader *s, char *data, size_t size) {
    if (data && size > 20 && size % 4 == 0 && *(uint32_t *)data == 0x07230203) {
        s->code = (uint32_t *)data;
        s->code_bytes = size;
        return true;
    }
    free(data);
    return false;
}

static const char UNFINISHED[] = "new-";

struct cached { char name[64]; struct timespec used; off_t size; };

static int by_age(const void *a, const void *b) {
    const struct timespec *x = &((const struct cached *)a)->used, *y = &((const struct cached *)b)->used;
    return x->tv_sec != y->tv_sec ? (x->tv_sec > y->tv_sec) - (x->tv_sec < y->tv_sec) : (x->tv_nsec > y->tv_nsec) - (x->tv_nsec < y->tv_nsec);
}

static bool is_of_shader_cache(const char *name) {
    const char *ending = strrchr(name, '.');
    return (ending && !strcmp(ending, ".spv")) || !strncmp(name, UNFINISHED, sizeof UNFINISHED - 1);
}

static void delete_least_recently_used(const char *dir) {
    struct cached *files = NULL;
    size_t n = 0;
    off_t total = 0;
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat st;
    while (d && (e = readdir(d))) {
        if (!is_of_shader_cache(e->d_name) || strlen(e->d_name) >= sizeof files->name || fstatat(dirfd(d), e->d_name, &st, 0) || !S_ISREG(st.st_mode)) continue;
        if (n % 64 == 0) files = realloc(files, (n + 64) * sizeof *files);
        strcpy(files[n].name, e->d_name);
        files[n].used = st.st_mtim;
        files[n++].size = st.st_size;
        total += st.st_size;
    }
    if (total > CACHE_BYTES) qsort(files, n, sizeof *files, by_age);
    for (size_t i = 0; i < n && total > CACHE_BYTES; i++) {
        unlinkat(dirfd(d), files[i].name, 0);
        total -= files[i].size;
    }
    if (d) closedir(d);
    free(files);
}

static void mark_as_used(const char *path) {
    utimensat(AT_FDCWD, path, NULL, 0);
}

static void store(const char *dir, const char *path, const struct shader *s) {
    char temporary[PATH_MAX];
    snprintf(temporary, sizeof temporary, "%s/%sXXXXXX", dir, UNFINISHED);
    int fd = mkostemp(temporary, O_CLOEXEC);
    if (fd < 0) return;
    bool ok = write(fd, s->code, s->code_bytes) == (ssize_t)s->code_bytes;
    if (close(fd) || !ok || rename(temporary, path)) unlink(temporary);
}

static char *read_all(int fd, size_t *size) {
    struct stat st;
    char *data = NULL;
    *size = 0;
    if (!fstat(fd, &st) && (data = malloc(st.st_size + 1))) {
        ssize_t n = pread(fd, data, st.st_size, 0);
        *size = n < 0 ? 0 : n;
        data[*size] = 0;
    }
    return data;
}

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000ll + t.tv_nsec / 1000000;
}

static void limit_glslc(pid_t pid) {
    prlimit(pid, RLIMIT_AS, &(struct rlimit){(rlim_t)GLSLC_MIB << 20, (rlim_t)GLSLC_MIB << 20}, NULL);
    prlimit(pid, RLIMIT_CPU, &(struct rlimit){GLSLC_CPU_SECONDS, GLSLC_CPU_SECONDS}, NULL);
    prlimit(pid, RLIMIT_CORE, &(struct rlimit){0, 0}, NULL);
}

static void start_glslc(struct job *j, const char *glslc) {
    char *argv[] = {"glslc", "-O0", "--target-env=vulkan1.3", j->vertex ? "-fshader-stage=vert" : "-fshader-stage=frag", "-o", "-", "-", NULL};
    j->in = memfd_create("source", MFD_CLOEXEC);
    j->out = memfd_create("spirv", MFD_CLOEXEC);
    j->err = memfd_create("errors", MFD_CLOEXEC);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, j->in, 0);
    posix_spawn_file_actions_adddup2(&files, j->out, 1);
    posix_spawn_file_actions_adddup2(&files, j->err, 2);
    posix_spawnattr_t attributes;
    sigset_t none;
    sigemptyset(&none);
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK);
    posix_spawnattr_setsigmask(&attributes, &none);
    if (write(j->in, j->text, j->length) != (ssize_t)j->length || lseek(j->in, 0, SEEK_SET) || posix_spawn(&j->pid, glslc, &files, &attributes, argv, environ)) j->pid = 0;
    if (j->pid) limit_glslc(j->pid);
    j->deadline = now_ms() + GLSLC_SECONDS * 1000;
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&files);
}

static void keep_only_error_lines(const char *source, char *text, char *error, size_t size) {
    char *rest = text, *line, *mark;
    bool other_sampler = has_word_outside_comments(source, "samplerCube") || has_word_outside_comments(source, "sampler3D");
    while ((line = strsep(&rest, "\n")))
        if ((mark = strstr(line, " error: "))) {
            size_t n = strlen(error);
            bool texture = strstr(mark, "no matching overloaded function") && (other_sampler || strstr(mark, "'tex"));
            snprintf(error + n, size - n, "%s%.*s %s%s", n ? "\n" : "", (int)(mark - line), line, mark + 8 + strspn(mark + 8, " "),
                     texture ? ". Channels are sampler2D: cube maps and 3D textures are not supported" : "");
        }
}

static bool ends_before(pid_t pid, int64_t deadline) {
    struct pollfd process = {syscall(SYS_pidfd_open, pid, 0), POLLIN, 0};
    int ready;
    do ready = poll(&process, 1, deadline > now_ms() ? deadline - now_ms() : 0); while (ready < 0 && errno == EINTR);
    if (process.fd >= 0) close(process.fd);
    return ready > 0;
}

static void explain_failure(int status, char *text, size_t size) {
    if (WIFSIGNALED(status) && (WTERMSIG(status) == SIGXCPU || WTERMSIG(status) == SIGKILL))
        snprintf(text, size, "glslc was stopped, because this shader takes more than %d s to compile", GLSLC_CPU_SECONDS);
    else if (WIFSIGNALED(status)) snprintf(text, size, "glslc crashed on this shader: %s", strsignal(WTERMSIG(status)));
    else snprintf(text, size, "glslc failed without a message. Maybe the shader needs more than %d MiB to compile: look for macros that contain each other", GLSLC_MIB);
}

static bool finish_glslc(struct job *j, const char *scene, char *error, size_t size) {
    int status = -1;
    size_t n = 0;
    if (j->pid && !ends_before(j->pid, j->deadline)) kill(j->pid, SIGKILL);
    if (j->pid) while (waitpid(j->pid, &status, 0) < 0 && errno == EINTR) {}
    char *code = status ? NULL : read_all(j->out, &n);
    struct shader raw = {0};
    bool ok = take_code(&raw, code, n);
    if (ok) {
        char why_not[512];
        size_t before = strlen(error);
        j->shader->code = patch_spirv(raw.code, raw.code_bytes / 4, j->vertices, &j->shader->code_bytes, why_not, sizeof why_not);
        ok = j->shader->code;
        if (!ok) snprintf(error + before, size - before, "%s%s/%s: %s", before ? "\n" : "", scene, j->file, why_not);
    } else {
        char *text = read_all(j->err, &n);
        size_t before = strlen(error);
        keep_only_error_lines(j->text, text, error, size);
        char reason[256] = "glslc does not start";
        if (j->pid) explain_failure(status, reason, sizeof reason);
        if (strlen(error) == before) snprintf(error + before, size - before, "%s%s/%s: %s", before ? "\n" : "", scene, j->file, reason);
        free(text);
    }
    free(raw.code);
    close(j->in);
    close(j->out);
    close(j->err);
    return ok;
}

static bool find_packed(const char *pack, size_t size, struct shader *s) {
    for (size_t at = 0; at + 20 <= size;) {
        uint32_t n;
        memcpy(&n, pack + at + 16, 4);
        if (n > size - at - 20) return false;
        if (!memcmp(pack + at, s->cache_key, 16)) {
            char *copy = malloc(n);
            memcpy(copy, pack + at + 20, n);
            return take_code(s, copy, n);
        }
        at += 20 + n;
    }
    return false;
}

static uint64_t most_vertices(const struct scene_info *info, const struct pass *p) {
    return (uint64_t)p->vertices * (p->instances_param == NO_PARAM ? p->instances : info->params[p->instances_param].max);
}

bool compile_shaders(const struct scene_info *info, const struct passes *passes, bool ignore_cache, struct shaders *out, char *error, size_t size) {
    struct job jobs[MAX_PASSES * 2] = {0};
    int count = 0;
    bool ok = true;
    memset(out, 0, sizeof *out);
    *error = 0;
    for (int i = 0; i < passes->count; i++) {
        const struct pass *p = &passes->pass[i];
        if (*p->vert_file) jobs[count++] = (struct job){.shader = &out->vert[i], .file = p->vert_file, .vertex = true, .vertices = most_vertices(info, p)};
        jobs[count++] = (struct job){.shader = &out->frag[i], .file = p->frag_file};
        for (struct job *j = &jobs[count - 1 - !!*p->vert_file]; ok && j < jobs + count; j++) ok = assemble(j, info, passes, p, error, size);
        if (!ok) break;
    }

    char path[PATH_MAX + 64], glslc[PATH_MAX], cache[PATH_MAX];
    struct stat st = {0};
    size_t pack_size = 0;
    snprintf(path, sizeof path, "%s/shaders.bin", info->dir);
    char *pack = ignore_cache || !scene_is_shipped(info) ? NULL : read_file(path, &pack_size);
    bool have_glslc = find_glslc(glslc, sizeof glslc, &st), have_cache = !ignore_cache && cache_dir(cache, sizeof cache), stored = false;
    char names[MAX_PASSES * 2][PATH_MAX + 64];
    for (int i = 0; ok && i < count; i++) {
        struct job *j = &jobs[i];
        unsigned __int128 h = fnv1a_128_start();
        fnv1a_128(&h, compiler_options_and_patch_version, sizeof compiler_options_and_patch_version);
        fnv1a_128(&h, j->vertex ? "vert" : "frag", 5);
        fnv1a_128(&h, &j->vertices, sizeof j->vertices);
        fnv1a_128(&h, j->text, j->length);
        memcpy(j->shader->cache_key, &h, 16);
        if (pack && find_packed(pack, pack_size, j->shader)) continue;
        if (have_glslc) {
            fnv1a_128(&h, glslc, strlen(glslc));
            fnv1a_128(&h, &st.st_size, sizeof st.st_size);
            fnv1a_128(&h, &st.st_mtim, sizeof st.st_mtim);
        }
        if (have_cache) snprintf(names[i], sizeof names[i], "%s/%016llx%016llx.spv", cache, (unsigned long long)(h >> 64), (unsigned long long)h);
        size_t n = 0;
        char *cached = have_cache ? read_file(names[i], &n) : NULL;
        if (take_code(j->shader, cached, n)) {
            mark_as_used(names[i]);
            continue;
        }
        if (!have_glslc) {
            snprintf(error, size, "%s/%s: the program glslc is missing. Install the package shaderc (Arch, openSUSE) or glslc (Debian, Ubuntu, Fedora)", info->id, j->file);
            ok = false;
        } else j->needs_glslc = true;
    }
    for (int i = 0, next = 0, running = 0; i < count; i++) {
        struct job *j = &jobs[i];
        for (; next < count && running < MOST_GLSLC_AT_ONCE; next++)
            if (jobs[next].needs_glslc) {
                start_glslc(&jobs[next], glslc);
                running++;
            }
        if (j->needs_glslc) {
            bool good = finish_glslc(j, info->id, error, size);
            running--;
            if (good && have_cache) store(cache, names[i], j->shader);
            stored |= good;
            ok &= good;
        }
        free(j->text);
    }
    if (stored && have_cache) delete_least_recently_used(cache);
    free(pack);
    if (!ok) free_shaders(out);
    return ok;
}

void free_shaders(struct shaders *s) {
    for (int i = 0; i < MAX_PASSES; i++) {
        free(s->vert[i].code);
        free(s->frag[i].code);
    }
    memset(s, 0, sizeof *s);
}

bool pack_shaders(const struct shaders *s, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    for (int i = 0; i < MAX_PASSES * 2; i++) {
        const struct shader *q = i % 2 ? &s->frag[i / 2] : &s->vert[i / 2];
        uint32_t n = q->code_bytes;
        if (!n) continue;
        fwrite(q->cache_key, 16, 1, f);
        fwrite(&n, 4, 1, f);
        fwrite(q->code, n, 1, f);
    }
    bool ok = !ferror(f);
    return !fclose(f) && ok;
}
