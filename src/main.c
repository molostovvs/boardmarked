// boardmarkedd, the wallpaper daemon: the event loop and what connects the parts.
#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "crash.h"
#include "gpu.h"
#include "ipc.h"
#include "monitor.h"
#include "offscreen.h"
#include "linux-dmabuf-unstable-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace

static const double SETTLE = 0.02;         // seconds from a change of a file to reading it: editors make several
static const double RETRY = 1;             // seconds between attempts to reach Hyprland
static const double ANSWER = 4;            // seconds that a request waits for a scene to open

static char config_path[PATH_MAX], *config_text, config_error[1024];
static bool config_changed;
static struct watcher watcher;
static struct hypr hypr = {.events = -1};
static bool hypr_warned;
static volatile sig_atomic_t quit;

void die(const char *message) {
    fprintf(stderr, "%s\n", message);
    fflush(NULL);
    _exit(1);                              // the driver's exit handlers may hang after a lost device or beside a thread
}

static double seconds_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

// ---- config

static void find_config(void) {
    const char *dir = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    if (dir && *dir) snprintf(config_path, sizeof config_path, "%s/boardmarked/config.toml", dir);
    else snprintf(config_path, sizeof config_path, "%s/.config/boardmarked/config.toml", home ? home : "");
}

// The text of the config file, empty when there is none. NULL with config_error when it cannot be read.
static char *read_config(void) {
    FILE *f = fopen(config_path, "r");
    if (!f && errno == ENOENT) return strdup("");
    char *text = NULL;
    size_t size = 0;
    errno = 0;
    if (f && getdelim(&text, &size, 0, f) < 0 && !errno) text = strcpy(realloc(text, 1), "");
    if (!f || errno) {
        snprintf(config_error, sizeof config_error, "cannot read the file: %s", strerror(errno));
        free(text);
        text = NULL;
    }
    if (f) fclose(f);
    return text;
}

static void watch_files(void) {
    watch_begin(&watcher);
    watch_file(&watcher, config_path, &config_changed);
    for (struct monitor *m = monitors; m; m = m->next_monitor) monitor_watch(m, &watcher);
    watch_end(&watcher);
}

static bool files_changed(void) {
    bool changed = config_changed;
    for (const struct monitor *m = monitors; m; m = m->next_monitor) changed |= m->changed;
    return changed;
}

// Reads the config again. A file with an error changes nothing.
static void reload(bool reopen) {
    watch_files();
    bool scene_changed = reopen;
    for (const struct monitor *m = monitors; m; m = m->next_monitor) scene_changed |= m->changed;
    if (scene_changed) crash_forgive();
    config_changed = false;
    char *text = read_config();
    if (text && config_text && !strcmp(text, config_text) && !scene_changed) { free(text); return; }
    struct config new;
    if (text && config_parse(&new, text, config_error, sizeof config_error)) {
        config_free(&desktop.config);
        desktop.config = new;
        *config_error = 0;
    } else fprintf(stderr, "%s: %s\n", config_path, config_error);
    free(config_text);
    config_text = text;
    for (struct monitor *m = monitors; m; m = m->next_monitor) monitor_apply(m, reopen);
    watch_files();
}

// ---- Hyprland

static bool settings_open;

static bool ask_hyprland(void) {
    if (!hypr_is_connected(&hypr)) hypr_connect(&hypr);
    bool connected = hypr_is_connected(&hypr);
    char *answer = connected ? hypr_ask(&hypr) : NULL;
    bool answered = answer, known = !monitors;
    for (struct monitor *m = monitors; m; m = m->next_monitor) {
        if (answered) m->cover = hypr_cover(answer, m->name, settings_open);
        else if (!connected) m->cover = COVER_UNKNOWN;
        known |= m->cover != COVER_UNKNOWN;      // one that comes or goes may be unknown for a moment
    }
    free(answer);
    if (!known && !hypr_warned) fprintf(stderr, "warning: no answer from Hyprland, drawing even when covered\n");
    hypr_warned = !known;
    return answered;
}

static void find_hyprland(void) {
    struct ucred peer;
    socklen_t size = sizeof peer;
    if (getsockopt(wl_display_get_fd(desktop.display), SOL_SOCKET, SO_PEERCRED, &peer, &size)) return;
    hypr_find(&hypr, getenv("XDG_RUNTIME_DIR"), peer.pid);
}

// ---- status

static int length_of_utf8_character(const char *text) {
    const unsigned char *s = (const unsigned char *)text;
    int length = *s < 0x80 ? 1 : *s < 0xc2 ? 0 : *s < 0xe0 ? 2 : *s < 0xf0 ? 3 : *s < 0xf5 ? 4 : 0;
    for (int i = 1; i < length; i++)
        if ((s[i] & 0xc0) != 0x80) return 0;
    bool too_long = (*s == 0xe0 && s[1] < 0xa0) || (*s == 0xf0 && s[1] < 0x90);
    bool surrogate = *s == 0xed && s[1] >= 0xa0, beyond_unicode = *s == 0xf4 && s[1] >= 0x90;
    return too_long || surrogate || beyond_unicode ? 0 : length;
}

static void print_string(FILE *f, const char *s) {
    static const char replacement_character[] = "\xef\xbf\xbd";
    if (!s || !*s) { fputs("null", f); return; }
    fputc('"', f);
    for (int length; *s; s += length ? length : 1) {
        length = length_of_utf8_character(s);
        if (*s == '"' || *s == '\\') fprintf(f, "\\%c", *s);
        else if (length == 1 && *s < ' ') fprintf(f, "\\u%04x", *s);
        else if (length) fwrite(s, 1, length, f);
        else fputs(replacement_character, f);
    }
    fputc('"', f);
}

static void print_number(FILE *f, const char *key, bool known, double value) {
    if (known) fprintf(f, ", \"%s\": %.6g", key, value);
    else fprintf(f, ", \"%s\": null", key);
}

static char *status(bool costs) {
    char *text;
    size_t size;
    FILE *f = open_memstream(&text, &size);
    fprintf(f, "{\"version\": \"%s\", \"pid\": %d, \"config\": ", VERSION, getpid());
    print_string(f, config_path);
    fputs(", \"error\": ", f);
    print_string(f, config_error);
    fputs(", \"outputs\": [", f);
    for (struct monitor *m = monitors; m; m = m->next_monitor) {
        double gpu_ms = monitor_gpu_ms(m);
        fputs(m == monitors ? "{\"name\": " : ", {\"name\": ", f);
        print_string(f, m->name);
        fprintf(f, ", \"width\": %d, \"height\": %d, \"refresh\": %.6g, \"scene\": ", m->w, m->h, m->refresh);
        print_string(f, m->on_screen);
        fprintf(f, ", \"state\": \"%s\"", monitor_state(m));
        print_number(f, "fps", m->scene, monitor_rate(m));
        print_number(f, "scale", m->scene, m->info.scale);
        print_number(f, "gpu_ms", costs && m->scene && gpu_ms >= 0, gpu_ms);
        fputs(", \"error\": ", f);
        print_string(f, monitor_error(m));
        fputc('}', f);
    }
    fputs("]}\n", f);
    fclose(f);
    return text;
}

static void refuse(struct client *c, const char *problem, const char *what) {
    char *text, message[sizeof c->request + 64];
    size_t size;
    FILE *f = open_memstream(&text, &size);
    snprintf(message, sizeof message, "%s: %s", problem, what);
    fputs("{\"error\": ", f);
    print_string(f, message);
    fputs("}\n", f);
    fclose(f);
    ipc_answer(c, text);
    free(text);
}

static void step(struct client *c, const char *output, int by) {
    bool found = !*output;
    for (struct monitor *m = monitors; m; m = m->next_monitor)
        if (!*output || !strcmp(output, m->name)) {
            found = true;
            monitor_step(m, by);
        }
    if (!found) refuse(c, "no such output", output);
}

static void show(struct client *c, char *scene) {
    char *output = scene + strcspn(scene, " ");
    if (*output) *output++ = 0;
    reload(false);
    bool found = false;
    for (struct monitor *m = monitors; m; m = m->next_monitor)
        if (!*output || !strcmp(output, m->name)) found |= monitor_show(m, scene);
    if (!found) refuse(c, "the config does not name this scene", scene);
}

static void handle(struct client *c, double now) {
    const char *r = c->request;
    size_t word = strcspn(r, " ");
    const char *output = r + word + strspn(r + word, " ");
    c->answer_at_the_latest = now + ANSWER;
    if (word == 4 && !strncmp(r, "next", 4)) step(c, output, 1);
    else if (word == 8 && !strncmp(r, "previous", 8)) step(c, output, -1);
    else if (word == 4 && !strncmp(r, "show", 4)) show(c, c->request + word + strspn(r + word, " "));
    else if (!strcmp(r, "watch")) c->watching = true;
    else if (!strcmp(r, "reload")) reload(true);
    else {
        c->answer_at_the_latest = now;
        if (!strcmp(r, "pause")) desktop.paused = true;
        else if (!strcmp(r, "resume")) desktop.paused = false;
        else if (!strcmp(r, "quit")) quit = 1;
        else if (strcmp(r, "status")) refuse(c, "unknown request", r);
    }
}

// Answers the clients whose request is done. Returns when the next one has waited long enough.
static double answer_clients(struct ipc *ipc, double now) {
    double wake = INFINITY;
    for (int i = 0; i < IPC_CLIENTS; i++) {
        struct client *c = &ipc->client[i];
        if (c->fd < 0 || !c->asked || c->watching) continue;
        if (monitor_busy() && now < c->answer_at_the_latest) { wake = fmin(wake, c->answer_at_the_latest); continue; }
        char *text = status(true);
        ipc_answer(c, text);
        free(text);
    }
    return wake;
}

static bool cost_changed_clearly(double before, double now) { return fabs(now - before) > 0.1 + before / 4; }

enum { SECONDS_BETWEEN_COSTS = 3 };

static void tell_watchers(struct ipc *ipc, double now) {
    for (int i = 0; i < IPC_CLIENTS; i++) {
        struct client *c = &ipc->client[i];
        if (!c->watching) continue;
        double cost = 0;
        for (struct monitor *m = monitors; m; m = m->next_monitor) cost += fmax(monitor_gpu_ms(m), 0);
        bool first_cost = cost > 0 && !(c->last_cost > 0);
        bool new_cost = now - c->last_status_at >= SECONDS_BETWEEN_COSTS && cost_changed_clearly(c->last_cost, cost);
        char *without_costs = status(false);
        if (c->last_status && !strcmp(c->last_status, without_costs) && !first_cost && !new_cost) {
            free(without_costs);
            continue;
        }
        free(c->last_status);
        c->last_status = without_costs;
        c->last_status_at = now;
        c->last_cost = cost;
        char *text = status(true);
        ipc_tell(c, text);
        free(text);
    }
}

// ---- Wayland

static void on_global(void *data, struct wl_registry *r, uint32_t id, const char *name, uint32_t version) {
    if (!strcmp(name, wl_compositor_interface.name)) desktop.compositor = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    if (!strcmp(name, zwlr_layer_shell_v1_interface.name)) desktop.shell = wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, 1);
    if (!strcmp(name, wp_viewporter_interface.name)) desktop.viewporter = wl_registry_bind(r, id, &wp_viewporter_interface, 1);
    if (!strcmp(name, wl_output_interface.name)) monitor_add(r, id, version);
    if (!strcmp(name, zwp_linux_dmabuf_v1_interface.name) && version >= DMABUF_VERSION_WITH_FEEDBACK) gpu_ask_compositor(r, id);
}

static void on_global_remove(void *data, struct wl_registry *r, uint32_t id) {
    for (struct monitor *m = monitors; m; m = m->next_monitor)
        if (m->id == id) {
            monitor_remove(m);
            watch_files();
            return;
        }
}
static const struct wl_registry_listener registry_listener = {on_global, on_global_remove};

static void on_signal(int signal) { quit = 1; }

static void blame_the_scenes(void) {
    bool compositor_is_gone = wl_display_get_error(desktop.display);
    if (!compositor_is_gone) crash_blame_suspects();
}

static int run(void) {
    const char *runtime_dir = getenv("XDG_RUNTIME_DIR");
    char error[1024];
    static struct ipc ipc;
    if (!runtime_dir || !*runtime_dir) die("XDG_RUNTIME_DIR is not set");
    if (!ipc_open(&ipc, runtime_dir, error, sizeof error)) die(error);

    // Threads inherit the mask, so only ppoll below is interrupted.
    sigset_t blocked, usual;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGINT);
    sigprocmask(SIG_BLOCK, &blocked, &usual);
    struct sigaction on_quit = {.sa_handler = on_signal};
    sigaction(SIGTERM, &on_quit, NULL);
    sigaction(SIGINT, &on_quit, NULL);
    signal(SIGPIPE, SIG_IGN);
    crash_open(runtime_dir);
    vk_before_the_driver_ends_the_program = blame_the_scenes;

    struct wl_display *wl = desktop.display = wl_display_connect(NULL);
    if (!wl) die("cannot connect to a Wayland compositor");
    wl_registry_add_listener(wl_display_get_registry(wl), &registry_listener, NULL);
    wl_display_roundtrip(wl);
    wl_display_roundtrip(wl);              // the monitors describe themselves
    if (!desktop.compositor || !desktop.shell) die("this compositor has no wlr-layer-shell, so it cannot show a wallpaper");
    vk.preferred_device = gpu_of_compositor;
    vk_open(wl);
    desktop.loaded = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    watch_open(&watcher);
    find_config();
    config_parse(&desktop.config, "", error, sizeof error);
    reload(false);
    find_hyprland();

    enum { WAYLAND, HYPRLAND, FILES, LOADED, IPC, FDS = IPC + IPC_FDS };
    struct pollfd fds[FDS];
    double read_files = INFINITY, ask = 0;
    while (!quit) {
        if (wl_display_dispatch_pending(wl) < 0) die("the connection to the compositor is lost");
        double now = seconds_now();

        if (files_changed() && read_files == INFINITY) read_files = now + SETTLE;
        if (now >= read_files) {
            reload(false);
            read_files = INFINITY;
        }
        bool fresh = false, hidden = false;
        for (struct monitor *m = monitors; m; m = m->next_monitor) {
            if (m->fresh) {
                monitor_apply(m, false);
                fresh = true;
            }
            hidden |= !monitor_visible(m);
        }
        if (fresh) watch_files();
        if (fresh) ask = now;
        if (hypr_is_found(&hypr) && now >= ask) ask = ask_hyprland() ? INFINITY : now + RETRY;

        bool events = false;
        double tick = INFINITY;
        for (struct monitor *m = monitors; m; m = m->next_monitor) tick = fmin(tick, monitor_update(m, now, &events));
        double wake = fmin(read_files, answer_clients(&ipc, now));
        if (hypr_is_found(&hypr)) wake = fmin(wake, ask);
        tell_watchers(&ipc, now);

        if (wl_display_prepare_read(wl)) continue;      // the driver has read events for us
        wl_display_flush(wl);
        // Events that can wait for the next frame do not wake the daemon up.
        fds[WAYLAND] = (struct pollfd){wl_display_get_fd(wl), events || tick - now > 1 ? POLLIN : 0, 0};
        fds[HYPRLAND] = (struct pollfd){hypr.events, hidden || tick - now > 0.1 ? POLLIN : 0, 0};
        fds[FILES] = (struct pollfd){watcher.fd, POLLIN, 0};
        fds[LOADED] = (struct pollfd){desktop.loaded, POLLIN, 0};
        wake = fmin(fmin(wake, tick), ipc_poll(&ipc, fds + IPC));
        double wait = fmin(fmax(wake - now, 0), 1e6);
        if (ppoll(fds, FDS, &(struct timespec){wait, fmod(wait, 1) * 1e9}, &usual) < 0)
            for (int i = 0; i < FDS; i++) fds[i].revents = 0;

        now = seconds_now();
        if (fds[WAYLAND].revents || now >= tick) {
            if (wl_display_read_events(wl) < 0) die("the connection to the compositor is lost");
        } else wl_display_cancel_read(wl);
        if (hypr_is_connected(&hypr) && (fds[HYPRLAND].revents || now >= tick) && hypr_read(&hypr)) ask = now;
        if (fds[FILES].revents) watch_read(&watcher);
        if (fds[LOADED].revents) {
            monitor_finish();
            watch_files();
        }
        for (struct client *c; (c = ipc_read(&ipc, fds + IPC, now));) handle(c, now);
        bool somebody_watches = false;
        for (int i = 0; i < IPC_CLIENTS; i++) somebody_watches |= ipc.client[i].watching;
        if (somebody_watches != settings_open) {
            settings_open = somebody_watches;
            ask = now;
        }
    }
    answer_clients(&ipc, INFINITY);
    ipc_close(&ipc);
    fflush(NULL);
    _exit(0);                              // a thread may still be in the driver, whose exit handlers do not expect that
}

int main(int argc, char **argv) {
    if (argc > 1 && (!strcmp(argv[1], "render") || !strcmp(argv[1], "check") || !strcmp(argv[1], "compile"))) return offscreen(argc, argv);
    if (argc == 1) return run();
    bool help = !strcmp(argv[1], "--help") || !strcmp(argv[1], "-h");
    if (argc == 2 && !strcmp(argv[1], "--version")) { puts("boardmarkedd " VERSION); return 0; }
    fputs("usage: boardmarkedd             show the wallpaper until the end of the session\n"
          "       boardmarkedd --version\n"
          "       boardmarkedd --help\n"
          "\n"
          "Settings are in ~/.config/boardmarked/config.toml. `boardmarked` changes them and talks to the running daemon.\n",
          help ? stdout : stderr);
    return help ? 0 : 2;
}
