#include "cost.h"
#include <math.h>
#include <stdio.h>

enum { DRAWS_TO_FIND_THE_FASTEST = 3, TRIES_BEFORE_A_REFUSAL = 3, LONGEST_DRAW_MS = 100, LONGEST_DRAW_IN_SOFTWARE_MS = 500 };
const int growing_widths[] = {16, 64, 240, 720, 1720, 4300, 10000};
const int sizes_that_grow = sizeof growing_widths / sizeof *growing_widths;

double draw_gpu_ms(struct scene *s, struct output *o, const struct moment *m) {
    int image = vk_acquire(o);
    scene_draw(s, image, m);
    vk_submit(o, image, true);
    return vk_wait_for_gpu_ms(o, image);
}

double longest_draw_ms(void) { return vk.draws_in_software ? LONGEST_DRAW_IN_SOFTWARE_MS : LONGEST_DRAW_MS; }
static bool is_slow_also_without_other_programs(double ms) { return ms > 2 * longest_draw_ms(); }

double fastest_gpu_ms(struct scene *s, struct output *o, const struct moment *m) {
    double ms = INFINITY;
    for (int i = 0; i < DRAWS_TO_FIND_THE_FASTEST && !(i && is_slow_also_without_other_programs(ms)); i++) {
        s->still_passes_are_old = true;
        ms = fmin(ms, draw_gpu_ms(s, o, m));
    }
    return ms;
}

double expected_ms(const struct measured last[2], double pixels) {
    double ms_per_pixel = fmax(0, (last[1].ms - last[0].ms) / (last[1].pixels - last[0].pixels));
    return last[1].ms + ms_per_pixel * (pixels - last[1].pixels);
}

static bool measure(struct scene *s, uint32_t w, uint32_t h, const struct moment *m, struct measured *result) {
    struct output o = {0};
    if (!vk_open_output(&o, w, h)) return false;
    scene_start(s, &o);
    bool enough_memory = !s->out_of_memory;
    if (enough_memory) *result = (struct measured){(double)w * h, fastest_gpu_ms(s, &o, m)};
    vk_close_output(&o);
    scene_stop(s);
    return enough_memory;
}

static double ms_when_small_draws_only_wait(const struct measured *m, double pixels) { return m->ms * pixels / m->pixels; }

static double expected_ms_from_small_sizes(struct scene *s, uint32_t w, uint32_t h, const struct moment *m, struct measured last[2]) {
    double all_pixels = (double)w * h;
    last[0] = last[1] = (struct measured){0};
    for (int i = 0; i < sizes_that_grow && (uint32_t)growing_widths[i] < w; i++) {
        uint32_t sw = growing_widths[i], sh = fmax(1, round((double)h * sw / w));
        if (i > 1 && expected_ms(last, (double)sw * sh) > longest_draw_ms()) break;
        last[0] = last[1];
        if (!measure(s, sw, sh, m, &last[1])) return 0;
        if (last[1].ms > longest_draw_ms()) break;
        double at_most = ms_when_small_draws_only_wait(&last[1], all_pixels);
        if (at_most < longest_draw_ms()) return at_most;
    }
    return last[0].pixels ? expected_ms(last, all_pixels) : last[1].ms;
}

bool stops_the_desktop(struct scene *s, uint32_t w, uint32_t h, const struct moment *m, char *error, size_t size) {
    struct measured last[2];
    double ms;
    int tries = 0;
    do ms = expected_ms_from_small_sizes(s, w, h, m, last);
    while (ms > longest_draw_ms() && ++tries < TRIES_BEFORE_A_REFUSAL && !is_slow_also_without_other_programs(last[1].ms));
    if (ms <= longest_draw_ms()) return false;
    snprintf(error, size, "too slow: a frame at %ux%u would take about %.0f ms", w, h, ms);
    return true;
}
