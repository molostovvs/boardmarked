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

enum { HISTORY_SECONDS = 60 };
enum { CHECK_SECONDS = 90 };
static const double BUDGET_MS = 2, SAFE_MS = 50, LOWEST_SCALE = 0.1;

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
    if (scene->out_of_memory) die("not enough GPU memory for the images of this scene");
}

static void stop(void) {
    vk_close_output(&out);
    scene->type->stop(scene);
}

static double draw_gpu_ms(int64_t frame, double seconds) {
    double fps = info.fps ? info.fps : 30;
    int image = vk_acquire(&out);
    scene->type->frame(scene, image, &(struct moment){seconds, 1 / fps, fps, frame});
    vk_submit(&out, image);
    return vk_wait_for_gpu_ms(&out, image);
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
        int64_t frames_between = scene->needs_previous_frames ? lround(fmin(t > last ? t - last : t, HISTORY_SECONDS) * fps) - (frame && t > last) : 0;
        for (; frames_between > 0; frames_between--) draw_gpu_ms(frame++, t - frames_between / fps);
        draw_gpu_ms(frame++, t);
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

static double median_gpu_ms_at_full_clocks(double seconds) {
    enum { N = 60 };
    static int64_t frame;
    double ms[N], begun = now();
    int n = 0;
    do ms[n++ % N] = draw_gpu_ms(frame, frame / 30.0), frame++; while (now() - begun < seconds);
    n = n < N ? n : N;
    qsort(ms, n, sizeof *ms, by_value);
    return ms[n / 2];
}

static int warn_about_picture_and_count_endless_per_mille(FILE *warnings, int w, int h) {
    enum { FRAMES = 300, EARLY = 30, SAME = 2, DARK = 8 };
    double fps = info.fps ? info.fps : 30, begun = now();
    struct reader r = open_reader();
    size_t n = (size_t)w * h * 4;
    uint8_t *early = malloc(n), low[3] = {255, 255, 255}, high[3] = {0};
    int moved = 0;
    for (int i = 0; i < FRAMES && (i <= EARLY || now() - begun < 2); i++) {
        draw_gpu_ms(i, i / fps);
        if (i != EARLY) continue;
        read_pixels(&r);
        memcpy(early, r.pixels, n);
    }
    read_pixels(&r);
    size_t endless = 0;
    for (size_t i = 0; i < n; i++) {
        int v = r.pixels[i], k = i % 4;
        if (!k) endless += v == MARK_B && r.pixels[i + 1] == MARK_G && r.pixels[i + 2] == MARK_R;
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
    return endless * 4000 / n;
}

static void size_at(double scale, int w, int h, int *sw, int *sh) {
    *sw = fmax(1, round(w * scale));
    *sh = fmax(1, round(h * scale));
}

static double gpu_ms_at(int w, int h, double seconds) {
    start(w, h);
    double ms = draw_gpu_ms(0, 1);
    if (ms < SAFE_MS) ms = median_gpu_ms_at_full_clocks(seconds);
    stop();
    return ms;
}

static int measure_scene(FILE *to, int full_w, int full_h) {
    vk_open(NULL);
    double begun = now();
    info.mark_loops = true;
    if (!open_scene()) return failed(to, error);
    double compile_ms = (now() - begun) * 1e3;
    char *text = NULL;
    size_t length;
    FILE *warnings = open_memstream(&text, &length);
    bool scales = strcmp(info.engine, "terrain");
    int w, h, sw, sh;
    size_at(scales ? info.scale : 1, full_w, full_h, &w, &h);
    vk_open_output(&out, w, h);
    uint64_t before = vk.bytes_allocated_since_start;
    scene->type->start(scene, &out);
    double vram_mb = (vk.bytes_allocated_since_start - before) / 1048576.0;
    stop();

    const int growing_widths[] = {64, 240, 720, 1720, w};
    double ms = 0, pixels = 0;
    for (size_t i = 0; i < sizeof growing_widths / sizeof *growing_widths && pixels < (double)w * h; i++) {
        size_at(fmin(1, (double)growing_widths[i] / w), w, h, &sw, &sh);
        if (ms * sw * sh / fmax(pixels, 1) > SAFE_MS) break;
        pixels = (double)sw * sh;
        ms = gpu_ms_at(sw, sh, pixels < (double)w * h ? 0.1 : 1);
    }
    bool measured = pixels == (double)w * h;
    ms *= (double)w * h / pixels;

    double scale = 1, there = ms * full_w * full_h / ((double)w * h);
    while (scales && there > BUDGET_MS && scale > LOWEST_SCALE) {
        scale = fmax(LOWEST_SCALE, fmin(scale - 0.05, floor(scale * sqrt(BUDGET_MS / there) * 20 + 0.01) / 20));
        size_at(scale, full_w, full_h, &sw, &sh);
        there = gpu_ms_at(sw, sh, 0.2);
    }
    char message[256];
    int endless_per_mille = 0;
    if (there < SAFE_MS) {
        size_at(fmin(1, 720.0 / full_w) * fmin(1, scale * 2), full_w, full_h, &sw, &sh);
        start(sw, sh);
        endless_per_mille = warn_about_picture_and_count_endless_per_mille(warnings, sw, sh);
        stop();
    }
    if (endless_per_mille) {
        snprintf(message, sizeof message, "a loop does not end in %.1f %% of the pixels", endless_per_mille / 10.0);
        return failed(to, message);
    }
    if (scales && there > BUDGET_MS * 2) {
        snprintf(message, sizeof message, "too slow: a frame at %dx%d would take about %.0f ms, and one at scale %.1f takes %.0f ms", w, h, ms, scale, there);
        return failed(to, message);
    }
    scene->type->close(scene);
    if (!measured) fprintf(warnings, "gpu_ms is an estimate from a smaller size\n");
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
    for (int i = 0; i < param_count; i++) set_param(params[i]);
    if (rendering) {
        if (strcmp(info.engine, "terrain")) size_at(info.scale, w, h, &w, &h);
        return render(w, h, words[1], words + 2, count - 2);
    }
    if (checking) return check(w, h);

    struct passes passes;
    struct shaders shaders;
    if (!scene_passes(&info, &passes, error, sizeof error) || !compile_shaders(&info, &passes, true, &shaders, error, sizeof error)) die(error);
    if (!pack_shaders(&shaders, words[1])) die("cannot write the file");
    free_shaders(&shaders);
    return 0;
}
