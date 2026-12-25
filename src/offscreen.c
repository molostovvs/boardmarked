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
enum { CHECK_SECONDS = 90, PICTURE_SECONDS = 25, MOST_SLOW_FRAMES = 20 };
enum { SMALL_WIDTH = 720, FULL_BRIGHTNESS = 255 };
static const double BUDGET_MS = 2, EXPENSIVE_MS = 1, SAFE_MS = 50, LONGEST_DRAW_MS = 500, LOWEST_SCALE = 0.1;
static const double DEFAULT_MOMENT = 10, LATEST_MOMENT = 1e6, SHARE_OF_PEAK = 0.001, TOO_DARK_PEAK = 40, LEAST_DARK_SHARE = 0.5;
static const int growing_widths[] = {16, 64, 240, SMALL_WIDTH, 1720};
enum { SIZES = sizeof growing_widths / sizeof *growing_widths };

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

static bool is_made_of_shaders(void) { return strcmp(info.engine, "terrain"); }

static bool open_scene(void) {
    scene = (is_made_of_shaders() ? &shader_scene : &terrain_scene)->open(&info, error, sizeof error);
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

static double frames_per_second(void) { return info.fps ? info.fps : 30; }

static double draw_gpu_ms(int64_t frame, double seconds) {
    double fps = frames_per_second();
    int image = vk_acquire(&out);
    scene->type->frame(scene, image, &(struct moment){seconds, 1 / fps, fps, frame});
    vk_submit(&out, image);
    return vk_wait_for_gpu_ms(&out, image);
}

static bool set_param(const char *text) {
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
        if (!*end) return true;
        snprintf(error, sizeof error, "--param %s: this value has the wrong type", text);
        return false;
    }
    snprintf(error, sizeof error, "--param %s: the scene has no such parameter", text);
    return false;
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

static void size_at(double scale, int w, int h, int *sw, int *sh) {
    *sw = fmax(1, round(w * scale));
    *sh = fmax(1, round(h * scale));
}

struct measured { double pixels, ms; };

static double expected_ms(const struct measured last[2], double pixels) {
    double ms_per_pixel = fmax(0, (last[1].ms - last[0].ms) / (last[1].pixels - last[0].pixels));
    return last[1].ms + ms_per_pixel * (pixels - last[1].pixels);
}

static void refuse_before_a_draw_that_stops_the_desktop(int w, int h, double seconds) {
    struct measured last[2] = {0};
    for (int i = 0; i < SIZES && growing_widths[i] < w; i++) {
        int sw, sh;
        size_at((double)growing_widths[i] / w, w, h, &sw, &sh);
        double pixels = (double)sw * sh;
        if (i > 1 && expected_ms(last, pixels) > LONGEST_DRAW_MS) break;
        start(sw, sh);
        last[0] = last[1];
        last[1] = (struct measured){pixels, draw_gpu_ms(0, seconds)};
        stop();
        if (i && expected_ms(last, (double)w * h) < SAFE_MS) return;
    }
    double ms = last[0].ms ? expected_ms(last, (double)w * h) : 0;
    if (ms < LONGEST_DRAW_MS) return;
    snprintf(error, sizeof error, "too slow: a frame at %dx%d would take about %.0f ms", w, h, ms);
    die(error);
}

static void on_picture_timeout(int signal) {
    static const char message[] = "too slow: the picture was not ready after 25 s\n";
    _Static_assert(PICTURE_SECONDS == 25, "the message names the time");
    _exit(write(2, message, sizeof message - 1) < 0 ? 2 : 1);
}

static int render(int w, int h, const char *prefix, char **times, int count) {
    signal(SIGALRM, on_picture_timeout);
    alarm(PICTURE_SECONDS);
    vk_open(NULL);
    if (!open_scene()) die(error);
    if (is_made_of_shaders()) refuse_before_a_draw_that_stops_the_desktop(w, h, atof(*times));
    start(w, h);
    struct reader r = open_reader();
    double fps = frames_per_second();
    int64_t frame = 0;
    int slow_frames = 0;
    for (double last = 0, t; count--; last = t, times++) {
        alarm(PICTURE_SECONDS);
        t = atof(*times);
        int64_t frames_between = scene->needs_previous_frames ? lround(fmin(t > last ? t - last : t, HISTORY_SECONDS) * fps) - (frame && t > last) : 0;
        for (; frames_between > 0; frames_between--) {
            double ms = draw_gpu_ms(frame++, t - frames_between / fps);
            if (ms < SAFE_MS || ++slow_frames < MOST_SLOW_FRAMES) continue;
            snprintf(error, sizeof error, "too slow: a frame at %dx%d takes about %.0f ms, and this scene needs the frames before it", w, h, ms);
            die(error);
        }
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

static double median_gpu_ms_at_full_clocks(double at, double seconds) {
    enum { N = 60 };
    static int64_t frame;
    double ms[N], begun = now();
    int n = 0;
    do ms[n++ % N] = draw_gpu_ms(frame, at + frame / 30.0), frame++; while (now() - begun < seconds);
    n = n < N ? n : N;
    qsort(ms, n, sizeof *ms, by_value);
    return ms[n / 2];
}

struct look { double endless_share, mean, peak, dark_share; };

static struct look look_at_brightness(const uint8_t *bgra, size_t pixels) {
    size_t endless = 0, count[FULL_BRIGHTNESS + 1] = {0}, dark = 0, brighter = 0;
    double sum = 0;
    for (const uint8_t *p = bgra; p < bgra + pixels * 4; p += 4) {
        int brightness = lround(0.0722 * p[0] + 0.7152 * p[1] + 0.2126 * p[2]);
        endless += p[0] == MARK_B && p[1] == MARK_G && p[2] == MARK_R;
        count[brightness]++;
        sum += brightness;
    }
    for (int i = 0; i < (FULL_BRIGHTNESS + 1) / 4; i++) dark += count[i];
    int peak = FULL_BRIGHTNESS;
    while (peak && (brighter += count[peak]) <= pixels * SHARE_OF_PEAK) peak--;
    return (struct look){(double)endless / pixels, sum / pixels, peak, (double)dark / pixels};
}

static struct look warn_about_picture(FILE *warnings, int w, int h, double at) {
    enum { FRAMES = 300, SAME = 2, DARK = 8 };
    double begun = now();
    struct reader r = open_reader();
    size_t n = (size_t)w * h * 4;
    uint8_t *early = malloc(n), *late = malloc(n), low[3] = {255, 255, 255}, high[3] = {0};
    int moved = 0;
    for (int i = 0; i < FRAMES; i++) {
        bool last = i == FRAMES - 1, first = !i;
        if (!first && !last && now() - begun > 1) continue;
        draw_gpu_ms(i, info.loop + at - (FRAMES - 1 - i) / frames_per_second());
        if (!first && !last) continue;
        read_pixels(&r);
        memcpy(first ? early : late, r.pixels, n);
    }
    for (size_t i = 0; i < n; i++) {
        int v = late[i], k = i % 4;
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
    struct look look = look_at_brightness(late, n / 4);
    if (top <= DARK) fputs("the picture is black\n", warnings);
    else if (range <= SAME) fputs("the whole picture has one color\n", warnings);
    else if (moved <= SAME) fputs("the picture does not move\n", warnings);
    if (top > DARK && look.peak < TOO_DARK_PEAK)
        fprintf(warnings, "the picture is too dark to see: its brightest parts reach %.0f of 255, and at least %.0f is needed\n", look.peak, TOO_DARK_PEAK);
    if (look.dark_share < LEAST_DARK_SHARE)
        fprintf(warnings, "the picture is too bright behind text and icons: only %.0f %% of it is below a quarter of full brightness, and most of it should be\n",
                look.dark_share * 100);
    free(early);
    free(late);
    close_reader(&r);
    return look;
}

enum { BLOCK = 16, STEPS = 9, FRAMES_TO_SETTLE = 10 };
struct jump { double seconds, change, x, y; int moments; };

static void add_changes_of_blocks(const uint8_t *before, const uint8_t *after, int w, int h, float *change) {
    int columns = (w + BLOCK - 1) / BLOCK, rows = (h + BLOCK - 1) / BLOCK;
    memset(change, 0, columns * rows * sizeof *change);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++, before += 4, after += 4)
            change[y / BLOCK * columns + x / BLOCK] += (abs(after[0] - before[0]) + abs(after[1] - before[1]) + abs(after[2] - before[2])) / (3.0f * BLOCK * BLOCK);
}

static void find_jump_around(double moment, const struct reader *r, int w, int h, struct jump *worst) {
    static const double LEAST_CHANGE = 1, TIMES_THE_STEPS_BESIDE = 5;
    static int64_t frame;
    int columns = (w + BLOCK - 1) / BLOCK, blocks = columns * ((h + BLOCK - 1) / BLOCK), n = w * h * 4;
    uint8_t *before = malloc(n), *after = malloc(n);
    float *change = malloc(STEPS * blocks * sizeof *change);
    const int frame_at_moment = STEPS / 2 + 1;
    for (int i = scene->needs_previous_frames ? -FRAMES_TO_SETTLE : 0; i <= STEPS; i++) {
        draw_gpu_ms(frame++, info.loop + moment + (i - frame_at_moment) / frames_per_second());
        if (i < 0) continue;
        read_pixels(r);
        uint8_t *oldest = before;
        before = after;
        after = oldest;
        memcpy(after, r->pixels, n);
        if (i) add_changes_of_blocks(before, after, w, h, change + (i - 1) * blocks);
    }
    bool found = false;
    for (int i = blocks; i < (STEPS - 1) * blocks; i++) {
        double beside = fmax(change[i - blocks], change[i + blocks]);
        if (change[i] < fmax(LEAST_CHANGE, TIMES_THE_STEPS_BESIDE * beside)) continue;
        found = true;
        if (change[i] <= worst->change) continue;
        int block = i % blocks;
        worst->seconds = fmod(info.loop + moment + (i / blocks + 1 - frame_at_moment) / frames_per_second(), info.loop);
        worst->change = change[i];
        worst->x = fmin(1, (block % columns + 0.5) * BLOCK / w);
        worst->y = fmin(1, (block / columns + 0.5) * BLOCK / h);
    }
    worst->moments += found;
    free(before);
    free(after);
    free(change);
}

static void warn_about_jumps(FILE *warnings, int w, int h) {
    static const double LONGEST_SEARCH_SECONDS = 1;
    static const double shares_of_the_loop[] = {1 / 2., 1 / 3., 2 / 3., 1 / 4., 3 / 4., 1 / 5., 2 / 5., 3 / 5., 4 / 5., 1 / 6., 5 / 6., 0.0713, 0.3691, 0.6287, 0.9319};
    enum { MOMENTS = sizeof shares_of_the_loop / sizeof *shares_of_the_loop };
    static const char where[] = "%.0f %% from the left and %.0f %% from the top";
    char place[80];
    struct reader r = open_reader();
    struct jump end = {0}, middle = {0};
    double begun = now();
    find_jump_around(0, &r, w, h, &end);
    for (int i = 0; i < MOMENTS && now() - begun < LONGEST_SEARCH_SECONDS; i++) find_jump_around(info.loop * shares_of_the_loop[i], &r, w, h, &middle);
    close_reader(&r);
    snprintf(place, sizeof place, where, end.x * 100, end.y * 100);
    if (end.moments) fprintf(warnings, "the picture jumps at the end of the loop, when iTime goes from %g back to 0, most of all %s\n", info.loop, place);
    snprintf(place, sizeof place, where, middle.x * 100, middle.y * 100);
    if (middle.moments) fprintf(warnings, "the picture jumps between two frames, at iTime = %.2f most of all %s\n", middle.seconds, place);
}

static double gpu_ms_at(int w, int h, double at, double seconds) {
    start(w, h);
    double ms = draw_gpu_ms(0, at);
    if (ms < SAFE_MS) ms = median_gpu_ms_at_full_clocks(at, seconds);
    stop();
    return ms;
}

static VkPhysicalDeviceProperties first_device_that_draws(void) {
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ci = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance instance;
    VkPhysicalDevice devices[16];
    VkPhysicalDeviceProperties p = {.deviceName = "unknown"};
    uint32_t n = 16;
    if (vkCreateInstance(&ci, NULL, &instance) != VK_SUCCESS) return p;
    if (vkEnumeratePhysicalDevices(instance, &n, devices) < 0) n = 0;
    for (uint32_t i = 0; i < n; i++) {
        VkQueueFamilyProperties families[16];
        uint32_t count = 16;
        bool draws = false;
        vkGetPhysicalDeviceProperties(devices[i], &p);
        vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &count, families);
        for (uint32_t k = 0; k < count; k++) draws |= !!(families[k].queueFlags & VK_QUEUE_GRAPHICS_BIT);
        if (draws && p.apiVersion >= VK_API_VERSION_1_3) break;
    }
    vkDestroyInstance(instance, NULL);
    return p;
}

static int measure_scene(FILE *to, int full_w, int full_h, double at) {
    vk_open(NULL);
    VkPhysicalDeviceProperties device = first_device_that_draws();
    double begun = now();
    info.mark_loops = true;
    if (!open_scene()) return failed(to, error);
    double compile_ms = (now() - begun) * 1e3;
    char *text = NULL;
    size_t length;
    FILE *warnings = open_memstream(&text, &length);
    bool scales = is_made_of_shaders();
    int w, h, sw, sh;
    size_at(scales ? info.scale : 1, full_w, full_h, &w, &h);
    vk_open_output(&out, w, h);
    uint64_t before = vk.bytes_allocated_since_start;
    scene->type->start(scene, &out);
    double vram_mb = (vk.bytes_allocated_since_start - before) / 1048576.0;
    stop();

    struct measured last[2] = {0};
    for (int i = 0; i <= SIZES && last[1].pixels < (double)w * h; i++) {
        size_at(i < SIZES ? fmin(1, (double)growing_widths[i] / w) : 1, w, h, &sw, &sh);
        double pixels = (double)sw * sh;
        if (i > 1 && expected_ms(last, pixels) > SAFE_MS) break;
        last[0] = last[1];
        last[1] = (struct measured){pixels, gpu_ms_at(sw, sh, at, pixels < (double)w * h ? 0.1 : 0.6)};
    }
    bool measured = last[1].pixels == (double)w * h;
    double ms = expected_ms(last, (double)w * h);

    double scale = 1, there = expected_ms(last, (double)full_w * full_h);
    while (scales && there > BUDGET_MS && scale > LOWEST_SCALE) {
        scale = fmax(LOWEST_SCALE, fmin(scale - 0.05, floor(scale * sqrt(BUDGET_MS / there) * 20 + 0.01) / 20));
        size_at(scale, full_w, full_h, &sw, &sh);
        there = gpu_ms_at(sw, sh, at, 0.2);
    }
    char message[256];
    struct look look = {0};
    bool can_look = there < SAFE_MS;
    if (can_look) {
        int small_w, small_h;
        size_at(fmin(1, (double)SMALL_WIDTH / full_w) * fmin(1, scale * 2), full_w, full_h, &small_w, &small_h);
        bool real_size = measured && ms < 2 * BUDGET_MS;
        sw = real_size ? w : small_w;
        sh = real_size ? h : small_h;
        start(sw, sh);
        look = warn_about_picture(warnings, sw, sh, at);
        stop();
        if (scales && info.fps && look.endless_share == 0) {
            start(small_w, small_h);
            warn_about_jumps(warnings, small_w, small_h);
            stop();
        }
    }
    int endless_per_mille = look.endless_share * 1000;
    if (endless_per_mille) {
        snprintf(message, sizeof message, "a loop does not end in %.1f %% of the pixels", endless_per_mille / 10.0);
        return failed(to, message);
    }
    if (scales && there > BUDGET_MS * 2) {
        snprintf(message, sizeof message, "too slow: a frame at %dx%d would take about %.0f ms, and one at scale %.1f takes %.0f ms", w, h, ms, scale, there);
        return failed(to, message);
    }
    scene->type->close(scene);
    if (ms > EXPENSIVE_MS && device.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU) {
        fprintf(warnings, "a frame takes %.1f ms at %dx%d, and a wallpaper should stay below %.0f ms: the guide has a table of cheaper techniques", ms, w, h, EXPENSIVE_MS);
        if (scales && scale < info.scale) fprintf(warnings, ". With `scale = %.2f` in scene.toml it takes less than %.0f ms", scale, BUDGET_MS);
        fputc('\n', warnings);
    }
    if (!measured) fprintf(warnings, "gpu_ms is an estimate from a smaller size\n");
    fclose(warnings);
    fprintf(to, "{\"ok\": true, \"width\": %d, \"height\": %d, \"device\": ", w, h);
    print_string(to, device.deviceName, strlen(device.deviceName));
    fprintf(to, ", \"at\": %.10g, \"gpu_ms\": %.3f, \"vram_mb\": %.1f, \"compile_ms\": %.0f, \"scale\": %.2f, ", at, ms, vram_mb, compile_ms, scale);
    if (can_look) fprintf(to, "\"mean\": %.1f, \"peak\": %.0f, \"dark\": %.3f, ", look.mean, look.peak, look.dark_share);
    fputs("\"errors\": [], \"warnings\": [", to);
    char *line, *left = text;
    for (const char *comma = ""; (line = strsep(&left, "\n")) && *line; comma = ", ") {
        fputs(comma, to);
        print_string(to, line, strlen(line));
    }
    fputs("]}\n", to);
    return 0;
}

static int check(int w, int h, double at) {
    fflush(stdout);
    int result = memfd_create("result", MFD_CLOEXEC), messages = memfd_create("messages", MFD_CLOEXEC), status = 0;
    pid_t child = fork();
    if (!child) {
        dup2(messages, 2);
        alarm(CHECK_SECONDS);
        FILE *to = fdopen(result, "w");
        int code = measure_scene(to, w, h, at);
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
                                "       boardmarkedd check SCENE [--size WxH] [--param name=value]... [--at SECONDS]\n"
                                "       boardmarkedd compile SCENE FILE";
    bool rendering = !strcmp(argv[1], "render"), checking = !strcmp(argv[1], "check");
    char *words[argc], *params[argc];
    int count = 0, param_count = 0, w = 3440, h = 1440;
    double scale = 0, at = DEFAULT_MOMENT;
    for (int i = 2; i < argc; i++) {
        bool more = i + 1 < argc;
        if (!strcmp(argv[i], "--size") && more) {
            if (sscanf(argv[++i], "%dx%d", &w, &h) != 2 || w < 1 || h < 1 || w > 16384 || h > 16384) die(usage);
        } else if (!strcmp(argv[i], "--scale") && more && rendering) {
            if ((scale = atof(argv[++i])) < 0.1 || scale > 1) die("--scale goes from 0.1 to 1");
        } else if (!strcmp(argv[i], "--param") && more && (rendering || checking)) params[param_count++] = argv[++i];
        else if (!strcmp(argv[i], "--at") && more && checking) {
            char *end;
            at = strtod(argv[++i], &end);
            if (*end || !(at >= 0 && at <= LATEST_MOMENT)) die("--at needs a time in seconds");
        }
        else if (!strncmp(argv[i], "--", 2)) die(usage);
        else words[count++] = argv[i];
    }
    if (count < (rendering ? 3 : checking ? 1 : 2) || (!rendering && count > (checking ? 1 : 2))) die(usage);
    if (!find(words[0])) {
        if (checking) return failed(stdout, error);
        die(error);
    }
    if (scale) info.scale = scale;
    for (int i = 0; i < param_count; i++) {
        if (set_param(params[i])) continue;
        if (checking) return failed(stdout, error);
        die(error);
    }
    if (rendering) {
        if (strcmp(info.engine, "terrain")) size_at(info.scale, w, h, &w, &h);
        return render(w, h, words[1], words + 2, count - 2);
    }
    if (checking) return check(w, h, at);

    struct passes passes;
    struct shaders shaders;
    if (!scene_passes(&info, &passes, error, sizeof error) || !compile_shaders(&info, &passes, true, &shaders, error, sizeof error)) die(error);
    if (!pack_shaders(&shaders, words[1])) die("cannot write the file");
    free_shaders(&shaders);
    return 0;
}
