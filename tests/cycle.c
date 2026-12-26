#include "scene.h"
#include "vk.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 1280, H = 540, GROWTH_KB = 500 };
enum { FRESH, AFTER_COVERED, AFTER_RESIZE, PARTS };

void die(const char *message) { fprintf(stderr, "%s\n", message); exit(1); }

static long anonymous_kb_without_free_heap(void) {
    malloc_trim(0);
    char line[256];
    long kb = -1;
    FILE *f = fopen("/proc/self/smaps_rollup", "r");
    while (f && kb < 0 && fgets(line, sizeof line, f)) sscanf(line, "Anonymous: %ld", &kb);
    if (kb < 0) die("no /proc/self/smaps_rollup");
    fclose(f);
    return kb;
}

int main(int argc, char **argv) {
    static struct scene_info info;
    char error[1024];
    if (argc != 3) die("usage: cycle SCENE TIMES");
    if (!scene_find(argv[1], &info, error, sizeof error)) die(error);
    vk_open(NULL);
    int times = atoi(argv[2]);
    long before = 0;
    int64_t frame = 0;
    for (int i = 0; i < times; i++) {
        if (i == times / 4) before = anonymous_kb_without_free_heap();
        struct scene *s = scene_open(&info, error, sizeof error);
        if (!s) die(error);
        for (int part = 0; part < PARTS; part++) {
            struct output o = {0};
            int shrink = part == AFTER_RESIZE ? 2 : 1;
            vk_open_output(&o, W / shrink, H / shrink);
            scene_start(s, &o);
            for (int k = 0; k < 3; k++, frame++) {
                int image = vk_acquire(&o);
                scene_draw(s, image, &(struct moment){frame / 30.0, 1 / 30.0, 30, frame});
                vk_submit(&o, image, false);
            }
            vk_close_output(&o);
            scene_stop(s);
        }
        scene_close(s);
    }
    long growth = anonymous_kb_without_free_heap() - before;
    printf("%s: %ld KB more after %d cycles\n", argv[1], growth, times - times / 4);
    return growth > GROWTH_KB;
}
