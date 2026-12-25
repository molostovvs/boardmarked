// Drawing without a desktop, for the tests:
//   boardmarkedd render OUT_PREFIX T...  render frames of the terrain to PPM files
//   boardmarkedd bench                   GPU and CPU time per frame
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "offscreen.h"
#include "scene.h"
#include "vk.h"

enum { W = 3440, H = 1440 };

static struct output out;
static struct scene *scene;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static int by_value(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return (d > 0) - (d < 0); }

static void draw(int image, double t) {
    scene->type->frame(scene, image, &(struct moment){.seconds = t});
    vk_submit(&out, image);
}

static void write_ppm(const char *name, const uint8_t *bgra) {
    FILE *o = fopen(name, "wb");
    if (!o) die(name);
    fprintf(o, "P6 %d %d 255\n", W, H);
    uint8_t *row = malloc(W * 3);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++, bgra += 4)
            for (int k = 0; k < 3; k++) row[x * 3 + k] = bgra[2 - k];
        fwrite(row, 3, W, o);
    }
    free(row);
    fclose(o);
}

int offscreen(int argc, char **argv) {
    vk_open(NULL);
    struct scene_info info = {.id = "terrain", .engine = "terrain"};
    char error[1024];
    const char *data = getenv("BOARDMARKED_DATA");
    snprintf(info.dir, sizeof info.dir, "%s/scenes/terrain", data ? data : DATA_DIR);
    if (!(scene = terrain_scene.open(&info, error, sizeof error))) die(error);
    vk_open_output(&out, W, H);
    scene->type->start(scene, &out);
    if (!strcmp(argv[1], "render")) {
        uint8_t *px;
        VkBuffer b = vk_buffer((VkDeviceSize)W * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        vk_map(b, (void **)&px);
        for (int i = 3; i < argc; i++) {
            char name[512];
            draw(vk_acquire(&out), atof(argv[i]));
            VkCommandBuffer c = vk_begin_once();
            vk_read(&out, c, b);
            vk_end_once(c);
            snprintf(name, sizeof name, "%s-%s.ppm", argv[2], argv[i]);
            write_ppm(name, px);
        }
        return 0;
    }
    enum { WARM = 600, N = 1200 };
    static double gpu[N], cpu[N];
    for (int i = -WARM; i < N; i++) {
        double a = now();
        draw(vk_acquire(&out), (i + WARM) / 30.0);
        double b = now(), ms = vk_wait(&out, 0);
        if (i >= 0) { gpu[i] = ms; cpu[i] = (b - a) * 1e3; }
    }
    qsort(gpu, N, sizeof *gpu, by_value);
    qsort(cpu, N, sizeof *cpu, by_value);
    printf("GPU ms/frame: median %.3f  p95 %.3f   CPU ms per frame: median %.3f\n", gpu[N / 2], gpu[N * 95 / 100], cpu[N / 2]);
    return 0;
}
