// Drawing without a desktop, for previews, tests and shaders that nobody has seen before:
//   boardmarkedd render SCENE OUT_PREFIX [--size WxH] [--scale S] [--param name=value]... T...
//   boardmarkedd check SCENE [--size WxH]
//   boardmarkedd compile SCENE FILE        write the shaders.bin that ships with a scene; needs no GPU
#define _GNU_SOURCE
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "compile.h"
#include "offscreen.h"
#include "scene.h"
#include "vk.h"

enum { HISTORY = 60 };              // seconds that `render` draws before a moment, for buffers that remember
enum { CHECK_SECONDS = 90 };        // a check that takes longer ends
static const double BUDGET_MS = 2, SLOWEST_MS = 100;

static struct output out;
static struct scene *scene;
static struct scene_info info;
static char error[8192];

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static int by_value(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return (d > 0) - (d < 0); }

static bool find(const char *name) {
    char path[PATH_MAX];
    return scene_find(strchr(name, '/') && realpath(name, path) ? path : name, &info, error, sizeof error);
}

static bool open_scene(void) {
    scene = (strcmp(info.engine, "terrain") ? &shader_scene : &terrain_scene)->open(&info, error, sizeof error);
    return scene;
}

static void start(int w, int h) {
    vk_open_output(&out, w, h);
    scene->type->start(scene, &out);
}

static void stop(void) {
    vk_close_output(&out);
    scene->type->stop(scene);
}

// Draws one frame and returns its GPU time in ms.
static double draw(int64_t frame, double seconds) {
    double fps = info.fps ? info.fps : 30;
    int image = vk_acquire(&out);
    scene->type->frame(scene, image, &(struct moment){seconds, 1 / fps, fps, frame});
    vk_submit(&out, image);
    return vk_wait(&out, image);
}

static void set_param(const char *text) {
    const char *value = strchr(text, '=');
    for (int i = 0; value && i < info.param_count; i++) {
        struct param *p = &info.params[i];
        if (strlen(p->name) != (size_t)(value - text) || strncmp(p->name, text, value - text)) continue;
        value++;
        char *end = "";
        if (p->type == PARAM_COLOR) {
            long rgb = strtol(value + (*value == '#'), &end, 16);
            for (int k = 0; k < 3; k++) p->value[k] = (rgb >> (16 - 8 * k) & 255) / 255.0f;
        } else if (p->type == PARAM_BOOL) p->value[0] = !strcmp(value, "true");
        else p->value[0] = fminf(fmaxf(strtof(value, &end), p->min), p->max);
        if (*end) die("--param: this value has the wrong type");
        return;
    }
    die("--param: the scene has no such parameter");
}

static void write_ppm(const char *name, const uint8_t *bgra, int w, int h) {
    FILE *o = fopen(name, "wb");
    if (!o) die(name);
    fprintf(o, "P6 %d %d 255\n", w, h);
    uint8_t *row = malloc(w * 3);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++, bgra += 4)
            for (int k = 0; k < 3; k++) row[x * 3 + k] = bgra[2 - k];
        fwrite(row, 3, w, o);
    }
    free(row);
    fclose(o);
}

struct reader { VkBuffer buffer; VkDeviceMemory memory; uint8_t *pixels; };

static struct reader open_reader(void) {
    struct reader r = {vk_buffer((VkDeviceSize)out.image[0].w * out.image[0].h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT), 0, 0};
    r.memory = vk_map(r.buffer, (void **)&r.pixels);
    return r;
}

static void read_pixels(const struct reader *r) {
    VkCommandBuffer c = vk_begin_once();
    vk_read(&out, c, r->buffer);
    vk_end_once(c);
}

static void close_reader(struct reader *r) {
    vkDestroyBuffer(vk.dev, r->buffer, NULL);
    vkFreeMemory(vk.dev, r->memory, NULL);
}

static int render(int w, int h, const char *prefix, char **times, int count) {
    vk_open(NULL);
    if (!open_scene()) die(error);
    start(w, h);
    struct reader r = open_reader();
    double fps = info.fps ? info.fps : 30;
    int64_t frame = 0;
    for (double last = 0, t; count--; last = t, times++) {
        t = atof(*times);
        // The frames since the last moment, or since the start.
        int64_t n = scene->remembers ? lround(fmin(t > last ? t - last : t, HISTORY) * fps) - (frame && t > last) : 0;
        for (; n > 0; n--) draw(frame++, t - n / fps);
        draw(frame++, t);
        read_pixels(&r);
        char name[PATH_MAX];
        snprintf(name, sizeof name, "%s-%s.ppm", prefix, *times);
        write_ppm(name, r.pixels, w, h);
    }
    return 0;
}

static void print_string(FILE *to, const char *s, size_t n) {
    fputc('"', to);
    for (; n--; s++)
        if (*s == '"' || *s == '\\') fprintf(to, "\\%c", *s);
        else if ((unsigned char)*s < 32) fprintf(to, "\\u%04x", *s);
        else fputc(*s, to);
    fputc('"', to);
}

// One object for each line, which is `file:line: message`, `file: message` or only a message.
static void print_errors(FILE *to, char *lines) {
    char *line, *rest = lines, *comma = "";
    fputs("\"errors\": [", to);
    while ((line = strsep(&rest, "\n"))) {
        if (!*line) continue;
        size_t file = strcspn(line, ": ");
        int number = 0, after = 0;
        fprintf(to, "%s{\"file\": ", comma);
        if (line[file] == ':' && memchr(line, '/', file)) {
            print_string(to, line, file);
            line += file + 1;
            if (sscanf(line, "%d:%n", &number, &after) == 1 && after) line += after;
            line += *line == ' ';
        } else fputs("null", to);
        fprintf(to, number ? ", \"line\": %d, \"message\": " : ", \"line\": null, \"message\": ", number);
        print_string(to, line, strlen(line));
        fputc('}', to);
        comma = ", ";
    }
    fputs("]", to);
}

static int failed(FILE *to, char *lines) {
    fputs("{\"ok\": false, ", to);
    print_errors(to, lines);
    fputs(", \"warnings\": []}\n", to);
    return 1;
}

// Draws for a while, so that the clocks of the GPU go up, and returns the median time of a frame.
static double measure(double seconds) {
    enum { N = 60 };
    static int64_t frame;
    double ms[N], begun = now();
    int n = 0;
    do ms[n++ % N] = draw(frame, frame / 30.0), frame++; while (now() - begun < seconds);
    n = n < N ? n : N;
    qsort(ms, n, sizeof *ms, by_value);
    return ms[n / 2];
}

static void look_at_picture(FILE *warnings, int w, int h) {
    enum { FRAMES = 300, EARLY = 30, SAME = 2, DARK = 8 };
    double fps = info.fps ? info.fps : 30, begun = now();
    struct reader r = open_reader();
    size_t n = (size_t)w * h * 4;
    uint8_t *early = malloc(n), low[3] = {255, 255, 255}, high[3] = {0};
    int moved = 0;
    for (int i = 0; i < FRAMES && (i <= EARLY || now() - begun < 2); i++) {
        draw(i, i / fps);
        if (i != EARLY) continue;
        read_pixels(&r);
        memcpy(early, r.pixels, n);
    }
    read_pixels(&r);
    for (size_t i = 0; i < n; i++) {
        int v = r.pixels[i], k = i % 4;
        if (k == 3) continue;
        if (v < low[k]) low[k] = v;
        if (v > high[k]) high[k] = v;
        if (abs(v - early[i]) > moved) moved = abs(v - early[i]);
    }
    int range = 0, top = 0;
    for (int k = 0; k < 3; k++) {
        if (high[k] - low[k] > range) range = high[k] - low[k];
        if (high[k] > top) top = high[k];
    }
    if (top <= DARK) fputs("the picture is black\n", warnings);
    else if (range <= SAME) fputs("the whole picture has one color\n", warnings);
    else if (moved <= SAME) fputs("the picture does not move\n", warnings);
    free(early);
    close_reader(&r);
}

static int measure_scene(FILE *to, int w, int h) {
    vk_open(NULL);
    double begun = now();
    if (!open_scene()) return failed(to, error);
    double compile_ms = (now() - begun) * 1e3;
    char *text = NULL;
    size_t length;
    FILE *warnings = open_memstream(&text, &length);

    // Nobody knows how slow this shader is, and a long draw stops the whole desktop. So start with a few pixels.
    const int widths[] = {64, 480};
    double ms = 0, full = (double)w * h;
    bool fits = true;
    for (int i = 0; i < 2 && fits; i++) {
        int sw = widths[i] < w ? widths[i] : w, sh = fmax(1, round((double)h * sw / w));
        start(sw, sh);
        ms = draw(0, 1);
        if (ms < 50) ms = measure(0.1);
        double next = i ? full : 480.0 * 480 * h / w;
        fits = ms * next / (sw * sh) < SLOWEST_MS;
        ms *= full / (sw * sh);
        if (i && fits) look_at_picture(warnings, sw, sh);
        stop();
    }
    uint64_t rest = vk.allocated;
    vk_open_output(&out, w, h);
    uint64_t output = vk.allocated - rest;
    scene->type->start(scene, &out);
    double vram_mb = (vk.allocated - rest - output) / 1048576.0;
    if (fits) ms = measure(1);
    stop();
    scene->type->close(scene);

    bool scales = strcmp(info.engine, "terrain");
    double scale = ms <= BUDGET_MS || !scales ? 1 : fmax(0.1, floor(sqrt(BUDGET_MS / ms) * 20) / 20);
    if (!fits) {
        char message[256];
        snprintf(message, sizeof message, "too slow: a frame at %dx%d would take about %.0f ms. Is there a loop that does not end?", w, h, ms);
        return failed(to, message);
    }
    fclose(warnings);
    fprintf(to, "{\"ok\": true, \"gpu_ms\": %.3f, \"vram_mb\": %.1f, \"compile_ms\": %.0f, \"scale\": %.2f, \"errors\": [], \"warnings\": [", ms, vram_mb, compile_ms, scale);
    char *line, *left = text;
    for (const char *comma = ""; (line = strsep(&left, "\n")) && *line; comma = ", ") {
        fputs(comma, to);
        print_string(to, line, strlen(line));
    }
    fputs("]}\n", to);
    return 0;
}

// The drawing happens in a process of its own, because a bad shader can take the graphics driver down with it.
static int check(int w, int h) {
    fflush(stdout);
    int result = memfd_create("result", MFD_CLOEXEC), messages = memfd_create("messages", MFD_CLOEXEC), status = 0;
    pid_t child = fork();
    if (!child) {
        dup2(messages, 2);
        alarm(CHECK_SECONDS);
        FILE *to = fdopen(result, "w");
        int code = measure_scene(to, w, h);
        fclose(to);
        exit(code ? 3 : 0);
    }
    waitpid(child, &status, 0);
    char text[8192];
    ssize_t n = pread(messages, text, sizeof text - 1, 0);
    text[n > 0 ? n : 0] = 0;
    fputs(text, stderr);
    if (WIFEXITED(status) && (WEXITSTATUS(status) == 0 || WEXITSTATUS(status) == 3)) {
        for (off_t at = 0; (n = pread(result, text, sizeof text, at)) > 0; at += n) fwrite(text, 1, n, stdout);
        return WEXITSTATUS(status) != 0;
    }
    char message[512], *last = text + strlen(text);
    while (last > text && last[-1] == '\n') *--last = 0;
    while (last > text && last[-1] != '\n') last--;
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) snprintf(message, sizeof message, "the graphics driver needs more than %d s for this scene", CHECK_SECONDS);
    else snprintf(message, sizeof message, "the graphics driver failed on this scene%s%.300s", *last ? ": " : "", last);
    return failed(stdout, message);
}

int offscreen(int argc, char **argv) {
    static const char usage[] = "usage: boardmarkedd render SCENE OUT_PREFIX [--size WxH] [--scale S] [--param name=value]... T...\n"
                                "       boardmarkedd check SCENE [--size WxH]\n"
                                "       boardmarkedd compile SCENE FILE";
    bool rendering = !strcmp(argv[1], "render"), checking = !strcmp(argv[1], "check");
    char *words[argc], *params[argc];
    int count = 0, param_count = 0, w = 3440, h = 1440;
    double scale = 0;
    for (int i = 2; i < argc; i++) {
        bool more = i + 1 < argc;
        if (!strcmp(argv[i], "--size") && more) {
            if (sscanf(argv[++i], "%dx%d", &w, &h) != 2 || w < 1 || h < 1 || w > 16384 || h > 16384) die(usage);
        } else if (!strcmp(argv[i], "--scale") && more && rendering) {
            if ((scale = atof(argv[++i])) < 0.1 || scale > 1) die("--scale goes from 0.1 to 1");
        } else if (!strcmp(argv[i], "--param") && more && rendering) params[param_count++] = argv[++i];
        else if (!strncmp(argv[i], "--", 2)) die(usage);
        else words[count++] = argv[i];
    }
    if (count < (rendering ? 3 : checking ? 1 : 2) || (!rendering && count > (checking ? 1 : 2))) die(usage);
    if (!find(words[0])) {
        if (checking) return failed(stdout, error);
        die(error);
    }
    if (scale) info.scale = scale;
    if (strcmp(info.engine, "terrain")) { w = fmax(1, round(w * info.scale)); h = fmax(1, round(h * info.scale)); }
    for (int i = 0; i < param_count; i++) set_param(params[i]);
    if (rendering) return render(w, h, words[1], words + 2, count - 2);
    if (checking) return check(w, h);

    struct passes passes;
    struct shaders shaders;
    if (!scene_passes(&info, &passes, error, sizeof error) || !compile_shaders(&info, &passes, true, &shaders, error, sizeof error)) die(error);
    if (!pack_shaders(&shaders, words[1])) die("cannot write the file");
    return 0;
}
