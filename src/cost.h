#pragma once
#include "scene.h"
#include "vk.h"

struct measured { double pixels, ms; };

double draw_gpu_ms(struct scene *s, struct output *offscreen, const struct moment *m);
double fastest_gpu_ms(struct scene *s, struct output *offscreen, const struct moment *m);
double expected_ms(const struct measured last[2], double pixels);

enum { SAFE_MS = 50 };
extern const int growing_widths[];
extern const int sizes_that_grow;

double longest_draw_ms(void);
bool stops_the_desktop(struct scene *s, uint32_t w, uint32_t h, const struct moment *m, char *error, size_t size);
