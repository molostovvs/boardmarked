// boardmarkedd, the wallpaper daemon.
//   boardmarkedd render OUT_PREFIX T...  render frames offscreen to PPM files
//   boardmarkedd bench                   GPU and CPU time per offscreen frame
//   boardmarkedd run [FPS] [SECONDS]     layer-shell background
#define _GNU_SOURCE
#include <glob.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "scene.h"
#include "vk.h"
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace

static int W = 3440, H = 1440;

void die(const char *m) { fprintf(stderr, "%s\n", m); exit(1); }

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static int by_value(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return (d > 0) - (d < 0); }

static struct output out;
static struct scene *scene;

static void open_scene(void) {
    static struct scene_info info;
    char error[1024];
    const char *data = getenv("BOARDMARKED_DATA");
    snprintf(info.dir, sizeof info.dir, "%s/scenes/terrain", data ? data : DATA_DIR);
    if (!(scene = terrain_scene.open(&info, error, sizeof error))) die(error);
}

static void start(void) {
    vk_open_output(&out, W, H);
    scene->type->start(scene, &out);
}

static void stop(void) {
    vk_close_output(&out);
    scene->type->stop(scene);
}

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

static int offscreen(int argc, char **argv) {
    vk_open(NULL);
    open_scene();
    start();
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

static struct wl_compositor *comp;
static struct zwlr_layer_shell_v1 *shell;
static int configured, waiting;

static void reg_add(void *d, struct wl_registry *r, uint32_t id, const char *i, uint32_t v) {
    if (!strcmp(i, "wl_compositor")) comp = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    if (!strcmp(i, "zwlr_layer_shell_v1")) shell = wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, 1);
}
static void reg_del(void *d, struct wl_registry *r, uint32_t id) {}
static const struct wl_registry_listener reg_l = {reg_add, reg_del};

static void on_configure(void *d, struct zwlr_layer_surface_v1 *s, uint32_t serial, uint32_t w, uint32_t h) {
    zwlr_layer_surface_v1_ack_configure(s, serial);
    W = w; H = h; configured = 1;
}
static void on_closed(void *d, struct zwlr_layer_surface_v1 *s) { exit(0); }
static const struct zwlr_layer_surface_v1_listener ls_l = {on_configure, on_closed};

static void on_frame(void *d, struct wl_callback *cb, uint32_t t) { wl_callback_destroy(cb); waiting = 0; }
static const struct wl_callback_listener cb_l = {on_frame};

static char hypr_dir[108];

// Finds the Hyprland that owns our Wayland connection. HYPRLAND_INSTANCE_SIGNATURE is not enough:
// tmux keeps the value of a dead session.
static void find_hyprland(struct wl_display *wl) {
    struct ucred peer;
    socklen_t len = sizeof peer;
    const char *rt = getenv("XDG_RUNTIME_DIR");
    if (!rt || getsockopt(wl_display_get_fd(wl), SOL_SOCKET, SO_PEERCRED, &peer, &len)) return;
    char pat[256];
    glob_t g;
    snprintf(pat, sizeof pat, "%s/hypr/*/hyprland.lock", rt);
    if (!glob(pat, 0, NULL, &g))
        for (size_t i = 0; i < g.gl_pathc; i++) {
            FILE *f = fopen(g.gl_pathv[i], "r");
            int pid = 0;
            if (f && fscanf(f, "%d", &pid) == 1 && pid == peer.pid) {
                *strrchr(g.gl_pathv[i], '/') = 0;
                snprintf(hypr_dir, sizeof hypr_dir, "%s", g.gl_pathv[i]);
            }
            if (f) fclose(f);
        }
    globfree(&g);
}

static int hypr_socket(const char *name) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (!*hypr_dir || snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", hypr_dir, name) >= (int)sizeof a.sun_path) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return -1; }
    return fd;
}

// Hyprland sends frame callbacks to a fully covered layer too, so ask it. Any window counts as cover.
static int covered(void) {
    int fd = hypr_socket(".socket.sock"), n = 0;
    if (fd < 0) return 0;
    char b[2048], *p;
    size_t len = 0;
    ssize_t r;
    if (write(fd, "activeworkspace", 15) == 15)
        while (len < sizeof b - 1 && (r = read(fd, b + len, sizeof b - 1 - len)) > 0) len += r;
    close(fd);
    b[len] = 0;
    if ((p = strstr(b, "windows: "))) n = atoi(p + 9);
    return n > 0;
}

static int events = -1, hidden, warned;
static double retry;

// Hyprland drops an event client that falls behind, so connect again, at most every 5 s. Without a
// connection the wallpaper draws.
static void update_hidden(void) {
    int was = hidden, lost = events < 0;
    if (lost && now() >= retry) {
        events = hypr_socket(".socket2.sock");
        retry = now() + 5;
    }
    hidden = events >= 0 && covered();
    if (events < 0) {
        if (!warned) fprintf(stderr, "warning: no Hyprland event socket, drawing even when covered\n");
        warned = 1;
    } else {
        if (lost || hidden != was) fprintf(stderr, hidden ? "covered: stopped\n" : "visible: running\n");
        warned = 0;
    }
}

static int run(double fps, double seconds) {
    struct wl_display *wl = wl_display_connect(NULL);
    if (!wl) die("no wayland");
    struct wl_registry *reg = wl_display_get_registry(wl);
    wl_registry_add_listener(reg, &reg_l, NULL);
    wl_display_roundtrip(wl);
    if (!comp || !shell) die("no layer shell");
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct zwlr_layer_surface_v1 *ls =
        zwlr_layer_shell_v1_get_layer_surface(shell, surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "wallpaper");
    zwlr_layer_surface_v1_set_anchor(ls, 15);
    zwlr_layer_surface_v1_set_exclusive_zone(ls, -1);
    zwlr_layer_surface_v1_add_listener(ls, &ls_l, NULL);
    struct wl_region *none = wl_compositor_create_region(comp), *all = wl_compositor_create_region(comp);
    wl_region_add(all, 0, 0, 1 << 20, 1 << 20);
    wl_surface_set_input_region(surf, none);
    wl_surface_set_opaque_region(surf, all);
    wl_surface_commit(surf);
    while (!configured) wl_display_roundtrip(wl);

    vk_open(wl);
    out.surface = vk_surface(wl, surf);
    open_scene();
    int w = W, h = H;
    start();

    if (!getenv("NO_PAUSE")) find_hyprland(wl);
    update_hidden();
    struct pollfd pfd[2] = {{wl_display_get_fd(wl), POLLIN, 0}, {events, POLLIN, 0}};
    double period = 1 / fps, next = now() + period;
    int first = vk_acquire(&out);
    if (first >= 0) draw(first, 0);     // a first frame even when hidden, so the layer is never empty
    if (hidden) stop();
    double begun = now(), report = begun, t = 0;
    int frames = 0, skipped = 0;
    while (seconds <= 0 || now() - begun < seconds) {
        while (wl_display_prepare_read(wl)) wl_display_dispatch_pending(wl);
        wl_display_flush(wl);
        double wait = hidden ? 3600 : next - now();
        if (seconds > 0) wait = fmin(wait, begun + seconds - now());
        wait = fmax(wait, 0);
        pfd[0].events = hidden ? POLLIN : 0;    // while drawing, Wayland events wait for the next frame
        ppoll(pfd, 2, &(struct timespec){wait, fmod(wait, 1) * 1e9}, NULL);
        double woke = now();
        if (pfd[0].revents || woke >= next) wl_display_read_events(wl); else wl_display_cancel_read(wl);
        if (wl_display_dispatch_pending(wl) < 0) die("wayland connection lost");
        char junk[4096];
        if (pfd[1].revents && read(events, junk, sizeof junk) <= 0) {
            close(events);
            events = -1;
        }
        if (pfd[1].revents || (events < 0 && now() >= retry)) {
            int was = hidden;
            update_hidden();
            pfd[1].fd = events;
            if (!was && hidden) stop();    // Hyprland keeps showing the last frame
            if (was && !hidden) {
                w = W, h = H;
                start();
                waiting = 0;
                next = woke;
            }
        }
        if (!hidden && woke >= next) {
            next += period * (1 + floor((woke - next) / period));
            if (out.stale || w != W || h != H) {
                stop();
                w = W, h = H;
                start();
                waiting = 0;            // a failed present never commits, so its frame callback never comes
            }
            int image = waiting ? -1 : vk_acquire(&out);
            if (image < 0) skipped++;
            else {
                waiting = 1;
                wl_callback_add_listener(wl_surface_frame(surf), &cb_l, NULL);
                draw(image, t);
                t += period;            // a hidden wallpaper resumes where it stopped
                frames++;
            }
        }
        if (now() - report > 5) {
            fprintf(stderr, "%.1f fps drawn, %d ticks skipped\n", frames / (now() - report), skipped);
            report = now(); frames = skipped = 0;
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 3 && !strcmp(argv[1], "render")) return offscreen(argc, argv);
    if (argc > 1 && !strcmp(argv[1], "bench")) return offscreen(argc, argv);
    if (argc > 1 && !strcmp(argv[1], "run")) return run(argc > 2 ? atof(argv[2]) : 30, argc > 3 ? atof(argv[3]) : 0);
    die("usage: boardmarkedd render PREFIX T... | bench | run [FPS] [SECONDS]");
}
