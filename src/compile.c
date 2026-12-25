#define _GNU_SOURCE
#include "compile.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

enum { MAX_INCLUDES = 8, MAX_SOURCE = 4 << 20, CACHE_BYTES = 32 << 20 };
enum { LOOP_LIMIT = 1 << 16 };        // more passes through all loops of one pixel end them, so no shader can hang the GPU

// Part of the key. Raise the number when patch() changes.
static const char options[] = "-O0 --target-env=vulkan1.3 patch 1";

struct job { struct shader *shader; const char *file; char *text; size_t length; bool vertex; pid_t pid; int in, out, err; };

static char *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    struct stat st;
    char *data = NULL;
    if (f && !fstat(fileno(f), &st) && S_ISREG(st.st_mode) && st.st_size <= MAX_SOURCE && (data = malloc(st.st_size + 1))) {
        *size = fread(data, 1, st.st_size, f);
        data[*size] = 0;
    }
    if (f) fclose(f);
    return data;
}

static bool in_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// Finds a word outside of comments.
static bool has_word(const char *s, const char *word) {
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

// Copies a file of the scene to `out` with its includes in place. #line keeps the author's file names and lines.
static bool expand(FILE *out, const struct scene_info *info, const char *file, int depth, char *error, size_t size) {
    char path[PATH_MAX + 256];
    size_t length;
    snprintf(path, sizeof path, "%s/%s", info->dir, file);
    char *text = read_file(path, &length);
    if (!text) {
        snprintf(error, size, "%s/%s: cannot read the file, or it is larger than %d MiB", info->id, file, MAX_SOURCE >> 20);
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
                ok = expand(out, info, name, depth + 1, error, size);
                fprintf(out, "\n#line %d \"%s/%s\"\n", line + 1, info->id, file);
            }
        } else fwrite(s, 1, end - s, out);
    }
    free(text);
    return ok;
}

static void write_prelude(FILE *out, const struct scene_info *info) {
    fputs("#version 460\n"
          "#extension GL_GOOGLE_include_directive : require\n"
          "layout(push_constant, std430) uniform bm_Pass { vec3 iResolution; vec3 iChannelResolution[4]; };\n"
          "layout(set = 0, binding = 0, std140) uniform bm_Frame {\n"
          "    vec4 iDate; float iTime, iTimeDelta, iFrameRate; int iFrame;\n", out);
    static const char *const types[] = {"float", "int", "bool", "vec3"};
    for (int i = 0; i < info->param_count; i++)
        fprintf(out, "    layout(offset = %d) %s param_%s;\n", 32 + 16 * i, types[info->params[i].type], info->params[i].name);
    fputs("};\n"
          "layout(set = 0, binding = 1) uniform sampler2D iChannel0;\n"
          "layout(set = 0, binding = 2) uniform sampler2D iChannel1;\n"
          "layout(set = 0, binding = 3) uniform sampler2D iChannel2;\n"
          "layout(set = 0, binding = 4) uniform sampler2D iChannel3;\n"
          "const vec4 iMouse = vec4(0.0);\n"
          "const float iChannelTime[4] = float[4](0.0, 0.0, 0.0, 0.0);\n"
          "uint bm_loops = 0u;\n", out);
}

// Names that a WebGL shader may use for its own things, but that are keywords here.
static const char *const reserved[] = {"active", "buffer", "common", "filter", "half", "input", "output", "precise", "resource", "sample",
    "sampler", "samplerBuffer", "samplerShadow", "shared", "subpassInput", "subroutine", "texture1D", "texture3D", "textureBuffer", "textureCube"};

// What differs between WebGL and Vulkan, for shaders with mainImage.
static void write_webgl(FILE *out, const char *user, const struct pass *p) {
    fputs("const float iSampleRate = 44100.0;\n"
          // Cube maps and 3D textures are not supported. Reading one gives black, so the rest of the shader still works.
          "vec4 texture(sampler2D s, vec3 p) { return vec4(0.0); }\n"
          "vec4 texture(sampler2D s, vec3 p, float bias) { return vec4(0.0); }\n"
          "vec4 textureLod(sampler2D s, vec3 p, float lod) { return vec4(0.0); }\n"
          "vec4 texelFetch(sampler2D s, ivec3 p, int lod) { return vec4(0.0); }\n"
          "vec4 bm_coord;\n", out);
    if (!defines(user, "HW_PERFORMANCE")) fputs("#define HW_PERFORMANCE 1\n", out);
    if (!defines(user, "texture2D")) fputs("#define texture2D texture\n", out);
    for (size_t i = 0; i < sizeof reserved / sizeof *reserved; i++)
        if (!defines(user, reserved[i])) fprintf(out, "#define %s bm_%s\n", reserved[i], reserved[i]);
    // Buffers are stored with the bottom row first, as in WebGL. Only the screen starts at the top.
    if (p->target == SCREEN)
        fputs("#define gl_FragCoord bm_coord\n"
              "#define dFdy(x) (-dFdy(x))\n#define dFdyFine(x) (-dFdyFine(x))\n#define dFdyCoarse(x) (-dFdyCoarse(x))\n", out);
}

static bool assemble(struct job *j, const struct scene_info *info, const struct passes *all, const struct pass *p, char *error, size_t size) {
    char *user = NULL;
    size_t length;
    FILE *out = open_memstream(&user, &length);
    bool ok = (!*all->common || expand(out, info, all->common, 0, error, size)) && expand(out, info, j->file, 0, error, size);
    fclose(out);
    if (!ok) { free(user); return false; }

    bool image = !j->vertex && has_word(user, "mainImage"), points = j->vertex && p->topology == POINTS;
    out = open_memstream(&j->text, &j->length);
    write_prelude(out, info);
    if (image) write_webgl(out, user, p);
    if (points) fputs("#define main bm_main\n", out);
    fputs(user, out);
    fputs("\n#line 1 \"boardmarked\"\n", out);
    if (points) fputs("#undef main\nvoid main() { gl_PointSize = 1.0; bm_main(); }\n", out);
    if (image) {
        bool screen = p->target == SCREEN;
        if (screen) fputs("#undef gl_FragCoord\n", out);
        fprintf(out, "layout(location = 0) out vec4 bm_color;\nvoid main() {\n    vec4 c = vec4(0.0);\n    bm_coord = gl_FragCoord;\n%s"
                     "    mainImage(c, bm_coord.xy);\n    bm_color = %s;\n}\n",
                screen ? "    bm_coord.y = iResolution.y - bm_coord.y;\n" : "",
                screen || p->format == RGBA8 ? "mix(c, vec4(0.0), isnan(c))" : "c");
    }
    fclose(out);
    for (int i = 0; i < CHANNELS; i++) j->shader->reads[i] = has_word(user, (char[]){'i', 'C', 'h', 'a', 'n', 'n', 'e', 'l', '0' + i, 0});
    free(user);
    return true;
}

// FNV-1a with 128 bits.
static void hash(unsigned __int128 *h, const void *data, size_t n) {
    const unsigned __int128 prime = ((unsigned __int128)1 << 88) + 0x13b;
    for (const unsigned char *p = data; n--; p++) *h = (*h ^ *p) * prime;
}

static unsigned __int128 hash_start(void) { return ((unsigned __int128)0x6c62272e07bb0142 << 64) | 0x62b821756295c58d; }

// Its path, size and date stand for the version of the compiler, because asking it would start a process.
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
        s->size = size;
        return true;
    }
    free(data);
    return false;
}

struct cached { char name[64]; struct timespec used; off_t size; };

static int by_age(const void *a, const void *b) {
    const struct timespec *x = &((const struct cached *)a)->used, *y = &((const struct cached *)b)->used;
    return x->tv_sec != y->tv_sec ? (x->tv_sec > y->tv_sec) - (x->tv_sec < y->tv_sec) : (x->tv_nsec > y->tv_nsec) - (x->tv_nsec < y->tv_nsec);
}

// Deletes the files that were not used for the longest time.
static void prune(const char *dir) {
    struct cached *files = NULL;
    size_t n = 0;
    off_t total = 0;
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat st;
    while (d && (e = readdir(d))) {
        if (strlen(e->d_name) >= sizeof files->name || fstatat(dirfd(d), e->d_name, &st, 0) || !S_ISREG(st.st_mode)) continue;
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

static void store(const char *dir, const char *path, const struct shader *s) {
    char temporary[PATH_MAX];
    snprintf(temporary, sizeof temporary, "%s/new-XXXXXX", dir);
    int fd = mkostemp(temporary, O_CLOEXEC);
    if (fd < 0) return;
    bool ok = write(fd, s->code, s->size) == (ssize_t)s->size;
    if (close(fd) || !ok || rename(temporary, path)) unlink(temporary);
}

// Gives every local variable without a value 0, as WebGL does, and ends loops that run too long.
// `code` comes from glslc -O0, where every loop header ends with OpLoopMerge and OpBranch.
static uint32_t *patch(const uint32_t *code, size_t words, size_t *size) {
    enum { OpName = 5, OpTypeBool = 20, OpTypePointer = 32, OpConstant = 43, OpConstantNull = 46, OpFunction = 54, OpVariable = 59, OpLoad = 61,
           OpStore = 62, OpIAdd = 128, OpUGreaterThan = 172, OpLoopMerge = 246, OpBranch = 249, OpBranchConditional = 250, Function = 7 };
    uint32_t bound = code[3], next = bound, counter = 0, uint_type = 0, bool_type = 0;
    uint32_t *pointee = calloc(bound, 4), *null = calloc(bound, 4);
    size_t nulls = 0, loops = 0, variables = 0;
    #define EACH(i) for (size_t i = 5; i < words && code[i] >> 16; i += code[i] >> 16)
    EACH(i) {
        const uint32_t *w = code + i;
        switch (*w & 0xffff) {
        case OpName: if (!strcmp((const char *)(w + 2), "bm_loops")) counter = w[1]; break;
        case OpTypeBool: bool_type = w[1]; break;
        case OpTypePointer: pointee[w[1]] = w[3]; break;
        case OpVariable:
            if (w[2] == counter) uint_type = pointee[w[1]];
            if (w[3] != Function || *w >> 16 != 4) break;
            variables++;
            if (!null[pointee[w[1]]]) { null[pointee[w[1]]] = next++; nulls++; }
            break;
        case OpLoopMerge: loops++; break;
        }
    }
    uint32_t *out = malloc((words + nulls * 3 + variables + loops * 18 + 10) * 4), *q = out;
    uint32_t bool_id = bool_type ? bool_type : next++, one = next++, limit = next++;
    bool constants = false;
    #define PUT(op, ...) do { uint32_t a[] = {op, __VA_ARGS__}; a[0] |= (uint32_t)(sizeof a / 4) << 16; memcpy(q, a, sizeof a); q += sizeof a / 4; } while (0)
    memcpy(q, code, 20);
    q += 5;
    EACH(i) {
        const uint32_t *w = code + i;
        uint32_t op = *w & 0xffff, n = *w >> 16;
        if (op == OpFunction && !constants) {
            constants = true;
            for (uint32_t t = 0; t < bound; t++) if (null[t]) PUT(OpConstantNull, t, null[t]);
            if (!bool_type) PUT(OpTypeBool, bool_id);
            PUT(OpConstant, uint_type, one, 1);
            PUT(OpConstant, uint_type, limit, LOOP_LIMIT);
        }
        if (op == OpVariable && w[3] == Function && n == 4) PUT(OpVariable, w[1], w[2], w[3], null[pointee[w[1]]]);
        else if (op == OpLoopMerge && (w[n] & 0xffff) == OpBranch) {
            uint32_t before = next++, after = next++, over = next++;
            PUT(OpLoad, uint_type, before, counter);
            PUT(OpIAdd, uint_type, after, before, one);
            PUT(OpStore, counter, after);
            PUT(OpUGreaterThan, bool_id, over, after, limit);
            memcpy(q, w, n * 4);
            q += n;
            PUT(OpBranchConditional, over, w[1], w[n + 1]);
            i += n;             // the loop steps over the OpBranch
        } else {
            memcpy(q, w, n * 4);
            q += n;
        }
    }
    #undef PUT
    #undef EACH
    out[3] = next;
    free(pointee);
    free(null);
    *size = (q - out) * 4;
    return out;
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
    if (write(j->in, j->text, j->length) != (ssize_t)j->length || lseek(j->in, 0, SEEK_SET) || posix_spawn(&j->pid, glslc, &files, NULL, argv, environ)) j->pid = 0;
    posix_spawn_file_actions_destroy(&files);
}

// Keeps the lines about errors and drops what every one of them repeats.
static void add_errors(char *text, char *error, size_t size) {
    char *rest = text, *line, *mark;
    while ((line = strsep(&rest, "\n")))
        if ((mark = strstr(line, " error: "))) {
            size_t n = strlen(error);
            snprintf(error + n, size - n, "%s%.*s %s", n ? "\n" : "", (int)(mark - line), line, mark + 8 + strspn(mark + 8, " "));
        }
}

static bool finish_glslc(struct job *j, char *error, size_t size) {
    int status = -1;
    size_t n = 0;
    if (j->pid) while (waitpid(j->pid, &status, 0) < 0 && errno == EINTR) {}
    char *code = status ? NULL : read_all(j->out, &n);
    struct shader raw = {0};
    bool ok = take_code(&raw, code, n);
    if (ok) j->shader->code = patch(raw.code, raw.size / 4, &j->shader->size);
    else {
        char *text = read_all(j->err, &n);
        size_t before = strlen(error);
        add_errors(text, error, size);
        if (strlen(error) == before) snprintf(error + before, size - before, "%s%s: glslc failed", before ? "\n" : "", j->file);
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
        if (!memcmp(pack + at, s->key, 16)) {
            char *copy = malloc(n);
            memcpy(copy, pack + at + 20, n);
            return take_code(s, copy, n);
        }
        at += 20 + n;
    }
    return false;
}

bool compile_shaders(const struct scene_info *info, const struct passes *passes, bool fresh, struct shaders *out, char *error, size_t size) {
    struct job jobs[MAX_PASSES * 2] = {0};
    int count = 0;
    bool ok = true;
    memset(out, 0, sizeof *out);
    *error = 0;
    for (int i = 0; i < passes->count; i++) {
        const struct pass *p = &passes->pass[i];
        if (*p->vert) jobs[count++] = (struct job){.shader = &out->vert[i], .file = p->vert, .vertex = true};
        jobs[count++] = (struct job){.shader = &out->frag[i], .file = p->frag};
        for (struct job *j = &jobs[count - 1 - !!*p->vert]; ok && j < jobs + count; j++) ok = assemble(j, info, passes, p, error, size);
        if (!ok) break;
    }

    char path[PATH_MAX + 64], glslc[PATH_MAX], cache[PATH_MAX];
    struct stat st = {0};
    size_t pack_size = 0;
    snprintf(path, sizeof path, "%s/shaders.bin", info->dir);
    char *pack = fresh ? NULL : read_file(path, &pack_size);
    bool have_glslc = find_glslc(glslc, sizeof glslc, &st), have_cache = !fresh && cache_dir(cache, sizeof cache), stored = false;
    char names[MAX_PASSES * 2][PATH_MAX + 64];
    for (int i = 0; ok && i < count; i++) {
        struct job *j = &jobs[i];
        unsigned __int128 h = hash_start();
        hash(&h, options, sizeof options);
        hash(&h, j->vertex ? "vert" : "frag", 5);
        hash(&h, j->text, j->length);
        memcpy(j->shader->key, &h, 16);
        if (pack && find_packed(pack, pack_size, j->shader)) continue;
        if (have_glslc) {
            hash(&h, glslc, strlen(glslc));
            hash(&h, &st.st_size, sizeof st.st_size);
            hash(&h, &st.st_mtim, sizeof st.st_mtim);
        }
        snprintf(names[i], sizeof names[i], "%s/%016llx%016llx.spv", cache, (unsigned long long)(h >> 64), (unsigned long long)h);
        size_t n = 0;
        char *cached = have_cache ? read_file(names[i], &n) : NULL;
        if (take_code(j->shader, cached, n)) {
            utimensat(AT_FDCWD, names[i], NULL, 0);      // for prune()
            continue;
        }
        if (!have_glslc) {
            snprintf(error, size, "%s/%s: the program glslc is missing. Install the package shaderc (Arch, openSUSE) or glslc (Debian, Ubuntu, Fedora)", info->id, j->file);
            ok = false;
        } else start_glslc(j, glslc);
    }
    for (int i = 0; i < count; i++) {
        struct job *j = &jobs[i];
        if (j->in) {
            bool good = finish_glslc(j, error, size);
            if (good && have_cache) store(cache, names[i], j->shader);
            stored |= good;
            ok &= good;
        }
        free(j->text);
    }
    if (stored && have_cache) prune(cache);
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
        uint32_t n = q->size;
        if (!n) continue;
        fwrite(q->key, 16, 1, f);
        fwrite(&n, 4, 1, f);
        fwrite(q->code, n, 1, f);
    }
    bool ok = !ferror(f);
    return !fclose(f) && ok;
}
