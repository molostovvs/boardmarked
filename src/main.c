#define _GNU_SOURCE
#include <errno.h>
#include <malloc.h>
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
#include "kde.h"
#include "monitor.h"
#include "offscreen.h"
#include "session_bus.h"
#include "status.h"
#include "linux-dmabuf-unstable-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace

static const double SECONDS_FOR_EDITORS_TO_FINISH = 0.02;
static const double SECONDS_BETWEEN_TRIES_OF_HYPRLAND = 1;
static const double LONGEST_SECONDS_TO_AN_ANSWER = 4;
static const double LONGEST_WAIT = 1e6;

static char config_path[PATH_MAX], config_error[1024];
static bool config_changed;
static struct watcher watcher;
static struct hypr hypr = {.events = -1};
static struct session_bus session_bus;
static bool warned_about_hyprland;
static volatile sig_atomic_t quit;

void exit_without_handlers_of_the_driver(int code) {
    fflush(NULL);
    _exit(code);
}

void die(const char *message) {
    fprintf(stderr, "%s\n", message);
    exit_without_handlers_of_the_driver(1);
}

static double seconds_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static void find_config(void) {
    const char *dir = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    if (dir && *dir) snprintf(config_path, sizeof config_path, "%s/boardmarked/config.toml", dir);
    else snprintf(config_path, sizeof config_path, "%s/.config/boardmarked/config.toml", home ? home : "");
}

static char *read_config_or_null_with_error(void) {
    FILE *f = fopen(config_path, "r");
    bool there_is_none = !f && errno == ENOENT;
    if (there_is_none) return strdup("");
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
    for (const struct monitor *m = monitors; m; m = m->next_monitor) changed |= m->scene_files_changed;
    return changed;
}

static void choose_theme(void) {
    enum theme theme = config_theme(&desktop.config);
    bool light = theme == THEME_LIGHT || (theme == THEME_AUTO && session_bus.prefers_light);
    if (light == desktop.light_theme) return;
    desktop.light_theme = light;
    desktop.theme_changed_at = seconds_now();
}

static void read_config(void) {
    char error_before[sizeof config_error];
    strcpy(error_before, config_error);
    char *text = read_config_or_null_with_error();
    struct config new;
    if (text && config_parse(&new, text, config_error, sizeof config_error)) {
        config_free(&desktop.config);
        desktop.config = new;
        *config_error = 0;
    }
    if (*config_error && strcmp(config_error, error_before)) fprintf(stderr, "%s: %s\n", config_path, config_error);
    free(text);
    bool follows_the_desktop = config_theme(&desktop.config) == THEME_AUTO;
    bool needs_the_bus = follows_the_desktop || kde_is_found();
    if (!needs_the_bus) session_bus_close(&session_bus);
    else if (session_bus.socket == NO_BUS) session_bus_open(&session_bus);
    choose_theme();
}

static void reload(void) {
    watch_files();
    watch_read(&watcher);
    for (const struct monitor *m = monitors; m; m = m->next_monitor)
        if (m->scene_files_changed) crash_forgive();
    config_changed = false;
    read_config();
    for (struct monitor *m = monitors; m; m = m->next_monitor) monitor_apply(m);
    watch_files();
}

static bool settings_open;

static bool ask_hyprland(void) {
    if (!hypr_is_connected(&hypr)) hypr_connect(&hypr);
    bool connected = hypr_is_connected(&hypr);
    char *answer = connected ? hypr_ask(&hypr) : NULL;
    bool answered = answer, knows_one_monitor = !monitors;
    for (struct monitor *m = monitors; m; m = m->next_monitor) {
        if (answered) m->cover = hypr_cover(answer, m->name, settings_open);
        else if (!connected) m->cover = COVER_UNKNOWN;
        knows_one_monitor |= m->cover != COVER_UNKNOWN;
    }
    free(answer);
    if (!knows_one_monitor && !warned_about_hyprland) fprintf(stderr, "warning: no answer from Hyprland, drawing even when covered\n");
    warned_about_hyprland = !knows_one_monitor;
    return answered;
}

static void look_at_the_windows_of_kde(void) {
    kde_set_activity(session_bus.activity);
    bool windows_changed = kde_has_changed_since_the_last_question();
    for (struct monitor *m = monitors; m; m = m->next_monitor) {
        if (!windows_changed && !m->area_changed) continue;
        m->cover = kde_cover(m->name, (struct area){m->x, m->y, m->logical_w, m->logical_h});
        m->area_changed = false;
    }
}

static void find_hyprland(void) {
    struct ucred peer;
    socklen_t size = sizeof peer;
    if (getsockopt(wl_display_get_fd(desktop.display), SOL_SOCKET, SO_PEERCRED, &peer, &size)) return;
    hypr_find(&hypr, getenv("XDG_RUNTIME_DIR"), peer.pid);
}

static void refuse(struct client *c, const char *problem, const char *what) {
    char *text = status_refusal(problem, what);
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
    reload();
    bool found = false;
    for (struct monitor *m = monitors; m; m = m->next_monitor)
        if (!*output || !strcmp(output, m->name)) found |= monitor_show(m, scene);
    if (!found) refuse(c, "the config does not name this scene", scene);
}

static void handle(struct client *c, double now) {
    const char *r = c->request;
    size_t word = strcspn(r, " ");
    const char *output = r + word + strspn(r + word, " ");
    c->answer_at_the_latest = now + LONGEST_SECONDS_TO_AN_ANSWER;
    if (word == 4 && !strncmp(r, "next", 4)) step(c, output, 1);
    else if (word == 8 && !strncmp(r, "previous", 8)) step(c, output, -1);
    else if (word == 4 && !strncmp(r, "show", 4)) show(c, c->request + word + strspn(r + word, " "));
    else if (!strcmp(r, "watch")) c->watching = true;
    else if (!strcmp(r, "reload")) {
        crash_forgive();
        reload();
    }
    else {
        c->answer_at_the_latest = now;
        if (!strcmp(r, "pause")) desktop.paused_by_request = true;
        else if (!strcmp(r, "resume")) desktop.paused_by_request = false;
        else if (!strcmp(r, "quit")) quit = 1;
        else if (strcmp(r, "status")) refuse(c, "unknown request", r);
    }
}

static double answer_clients(struct ipc *ipc, double now) {
    double wake = INFINITY;
    for (int i = 0; i < IPC_CLIENTS; i++) {
        struct client *c = &ipc->client[i];
        if (!c->asked || c->watching) continue;
        if (files_changed() && !quit) continue;
        if (monitor_any_opens_a_scene() && now < c->answer_at_the_latest) { wake = fmin(wake, c->answer_at_the_latest); continue; }
        char *text = status_of_monitors(config_path, config_error, true);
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
        char *without_costs = status_of_monitors(config_path, config_error, false);
        if (c->last_status && !strcmp(c->last_status, without_costs) && !first_cost && !new_cost) {
            free(without_costs);
            continue;
        }
        free(c->last_status);
        c->last_status = without_costs;
        c->last_status_at = now;
        c->last_cost = cost;
        char *text = status_of_monitors(config_path, config_error, true);
        ipc_tell(c, text);
        free(text);
    }
}

static void on_global(void *data, struct wl_registry *r, uint32_t id, const char *name, uint32_t version) {
    if (!strcmp(name, wl_compositor_interface.name)) desktop.compositor = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    if (!strcmp(name, zwlr_layer_shell_v1_interface.name)) desktop.shell = wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, 1);
    if (!strcmp(name, wp_viewporter_interface.name)) desktop.viewporter_or_null = wl_registry_bind(r, id, &wp_viewporter_interface, 1);
    if (!strcmp(name, wl_output_interface.name)) monitor_add(r, id, version);
    if (!strcmp(name, zwp_linux_dmabuf_v1_interface.name) && version >= DMABUF_VERSION_WITH_FEEDBACK) gpu_ask_compositor(r, id);
    kde_on_global(r, id, name, version);
}

static void on_global_remove(void *data, struct wl_registry *r, uint32_t id) {
    for (struct monitor *m = monitors; m; m = m->next_monitor)
        if (m->global_id == id) {
            monitor_remove(m);
            watch_files();
            return;
        }
}
static const struct wl_registry_listener registry_listener = {on_global, on_global_remove};

static void on_signal(int signal) { quit = 1; }

static sigset_t block_quit_signals_also_in_later_threads(void) {
    sigset_t blocked, usual;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGINT);
    sigprocmask(SIG_BLOCK, &blocked, &usual);
    struct sigaction on_quit = {.sa_handler = on_signal};
    sigaction(SIGTERM, &on_quit, NULL);
    sigaction(SIGINT, &on_quit, NULL);
    return usual;
}

static void receive_globals(void) { wl_display_roundtrip(desktop.display); }
static void receive_descriptions_of_monitors(void) { wl_display_roundtrip(desktop.display); }

static void connect_to_compositor(void) {
    desktop.display = wl_display_connect(NULL);
    if (!desktop.display) die("cannot connect to a Wayland compositor");
    wl_registry_add_listener(wl_display_get_registry(desktop.display), &registry_listener, NULL);
    receive_globals();
    receive_descriptions_of_monitors();
    if (!desktop.compositor || !desktop.shell) die("this compositor has no wlr-layer-shell, so it cannot show a wallpaper");
}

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

    mallopt(M_ARENA_MAX, 1);
    sigset_t mask_that_lets_signals_quit = block_quit_signals_also_in_later_threads();
    signal(SIGPIPE, SIG_IGN);
    crash_open(runtime_dir);
    vk_before_the_driver_ends_the_program = blame_the_scenes;

    session_bus.socket = NO_BUS;
    find_config();
    config_parse(&desktop.config, "", error, sizeof error);
    read_config();
    connect_to_compositor();
    if (kde_is_found()) session_bus_follow_activities(&session_bus);
    struct wl_display *wl = desktop.display;
    vk.preferred_device = gpu_of_compositor;
    vk_open(wl);
    desktop.event_scene_has_opened = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    watch_open(&watcher);
    reload();
    find_hyprland();

    enum { WAYLAND, HYPRLAND, SESSION_BUS, FILES, LOADED, IPC, FDS = IPC + IPC_FDS };
    struct pollfd fds[FDS];
    double read_files_at = INFINITY, ask_hyprland_at = 0;
    while (!quit) {
        if (wl_display_dispatch_pending(wl) < 0) die("the connection to the compositor is lost");
        double now = seconds_now();

        if (files_changed() && read_files_at == INFINITY) read_files_at = now + SECONDS_FOR_EDITORS_TO_FINISH;
        if (now >= read_files_at) {
            reload();
            read_files_at = INFINITY;
        }
        bool monitors_changed = false, a_monitor_is_hidden = false;
        for (struct monitor *m = monitors; m; m = m->next_monitor) {
            if (m->needs_apply) {
                monitor_apply(m);
                monitors_changed = true;
            }
            a_monitor_is_hidden |= !monitor_visible(m);
        }
        if (monitors_changed) {
            watch_files();
            ask_hyprland_at = now;
        }
        if (hypr_is_found(&hypr) && now >= ask_hyprland_at) ask_hyprland_at = ask_hyprland() ? INFINITY : now + SECONDS_BETWEEN_TRIES_OF_HYPRLAND;
        if (kde_is_found()) look_at_the_windows_of_kde();

        bool a_monitor_waits_for_compositor = false;
        double tick = INFINITY;
        for (struct monitor *m = monitors; m; m = m->next_monitor) tick = fmin(tick, monitor_update(m, now, &a_monitor_waits_for_compositor));
        double wake = fmin(read_files_at, answer_clients(&ipc, now));
        if (hypr_is_found(&hypr)) wake = fmin(wake, ask_hyprland_at);
        tell_watchers(&ipc, now);

        bool driver_has_read_events_for_us = wl_display_prepare_read(wl);
        if (driver_has_read_events_for_us) continue;
        wl_display_flush(wl);
        bool compositor_can_wait_for_the_next_frame = !a_monitor_waits_for_compositor && tick - now <= 1;
        bool hyprland_can_wait_for_the_next_frame = !a_monitor_is_hidden && tick - now <= 0.1;
        fds[WAYLAND] = (struct pollfd){wl_display_get_fd(wl), compositor_can_wait_for_the_next_frame ? 0 : POLLIN, 0};
        fds[HYPRLAND] = (struct pollfd){hypr.events, hyprland_can_wait_for_the_next_frame ? 0 : POLLIN, 0};
        fds[SESSION_BUS] = (struct pollfd){session_bus.socket, POLLIN, 0};
        fds[FILES] = (struct pollfd){watcher.fd, POLLIN, 0};
        fds[LOADED] = (struct pollfd){desktop.event_scene_has_opened, POLLIN, 0};
        wake = fmin(fmin(wake, tick), ipc_poll(&ipc, fds + IPC));
        double wait = fmin(fmax(wake - now, 0), LONGEST_WAIT);
        if (ppoll(fds, FDS, &(struct timespec){wait, fmod(wait, 1) * 1e9}, &mask_that_lets_signals_quit) < 0)
            for (int i = 0; i < FDS; i++) fds[i].revents = 0;

        now = seconds_now();
        if (fds[WAYLAND].revents || now >= tick) {
            if (wl_display_read_events(wl) < 0) die("the connection to the compositor is lost");
        } else wl_display_cancel_read(wl);
        if (hypr_is_connected(&hypr) && (fds[HYPRLAND].revents || now >= tick) && hypr_read(&hypr)) ask_hyprland_at = now;
        if (fds[SESSION_BUS].revents) {
            session_bus_read(&session_bus);
            choose_theme();
        }
        if (fds[FILES].revents) watch_read(&watcher);
        if (fds[LOADED].revents) {
            monitor_take_opened_scenes();
            watch_files();
        }
        for (struct client *c; (c = ipc_read(&ipc, fds + IPC, now));) handle(c, now);
        bool somebody_watches = false;
        for (int i = 0; i < IPC_CLIENTS; i++) somebody_watches |= ipc.client[i].watching;
        if (somebody_watches != settings_open) {
            settings_open = somebody_watches;
            ask_hyprland_at = now;
        }
    }
    answer_clients(&ipc, INFINITY);
    ipc_close(&ipc);
    exit_without_handlers_of_the_driver(0);
}

int main(int argc, char **argv) {
    if (argc > 1 && (!strcmp(argv[1], "render") || !strcmp(argv[1], "check") || !strcmp(argv[1], "compile"))) exit_without_handlers_of_the_driver(offscreen(argc, argv));
    if (argc == 1) return run();
    bool help = !strcmp(argv[1], "--help") || !strcmp(argv[1], "-h");
    if (argc == 2 && !strcmp(argv[1], "--version")) { puts("boardmarkedd " VERSION); return 0; }
    fprintf(help ? stdout : stderr,
            "usage: boardmarkedd             show the wallpaper until the end of the session\n"
            "%s"
            "       boardmarkedd --version\n"
            "       boardmarkedd --help\n"
            "\n"
            "check measures a scene, render writes pictures of it at the given seconds, compile writes its compiled shaders.\n"
            "Settings are in ~/.config/boardmarked/config.toml. `boardmarked` changes them and talks to the running daemon.\n", offscreen_usage);
    return help ? 0 : 2;
}
