// Opens, starts, draws, stops, starts again and closes a scene many times. Fails when the memory of the process grows.
//   cycle SCENE TIMES
#include "scene.h"
#include "vk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 1280, H = 540, GROWTH_KB = 500 };

void die(const char *message) { fprintf(stderr, "%s\n", message); exit(1); }

// Without the pages of the driver's files, which come and go.
static long private_kb(void) {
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
        if (i == times / 4) before = private_kb();
        struct scene *s = (strcmp(info.engine, "terrain") ? &shader_scene : &terrain_scene)->open(&info, error, sizeof error);
        if (!s) die(error);
        for (int part = 0; part < 3; part++) {
            struct output o = {0};
            int half = part == 2 ? 2 : 1;        // the monitor changed its size
            vk_open_output(&o, W / half, H / half);
            s->type->start(s, &o);
            for (int k = 0; k < 3; k++, frame++) {
                int image = vk_acquire(&o);
                s->type->frame(s, image, &(struct moment){frame / 30.0, 1 / 30.0, 30, frame});
                vk_submit(&o, image);
            }
            vk_close_output(&o);
            s->type->stop(s);
        }
        s->type->close(s);
    }
    long growth = private_kb() - before;
    printf("%s: %ld KB more after %d cycles\n", argv[1], growth, times - times / 4);
    return growth > GROWTH_KB;
}
