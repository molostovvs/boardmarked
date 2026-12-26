#define _GNU_SOURCE
#include "desktop.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "org-kde-plasma-virtual-desktop-server-protocol.h"
#include "plasma-window-management-server-protocol.h"
#include "viewporter-server-protocol.h"
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-server-protocol.h"
#undef namespace

enum { LIMIT_SECONDS = 100, MAX_EVENT_STREAMS = 8, REFRESH_MHZ = 1000000 };

static const char INSTANCE[] = "0123456789abcdef0123456789abcdef01234567_1766700000_1234567890";

struct desktop desktop;

struct surface {
    struct screen *screen;
    struct wl_resource *pending_buffer, *shown_buffer;
    struct wl_listener shown_buffer_destroyed;
    struct wl_list pending_callbacks;
    struct wl_resource *layer;
    bool configured;
};

struct image {
    struct wl_listener destroyed;
    struct screen *screen;
};

static struct wl_event_source *limit;
static bool limit_reached;
static int question_socket, event_socket, event_stream[MAX_EVENT_STREAMS];

double seconds_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void remove_files(void) {
    char command[128];
    snprintf(command, sizeof command, "rm -rf '%s'", desktop.dir);
    CHECK(!system(command));
}

static void print_log(void) {
    char path[128], line[1024];
    snprintf(path, sizeof path, "%s/daemon.log", desktop.dir);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) fprintf(stderr, "boardmarkedd: %s", line);
    if (f) fclose(f);
}

_Noreturn static void give_up(const char *file, int line, const char *reason, const char *condition) {
    fprintf(stderr, "%s:%d: %s while waiting for: %s\n", file, line, reason, condition);
    print_log();
    if (desktop.daemon) kill(desktop.daemon, SIGKILL);
    remove_files();
    exit(1);
}

void desktop_turn(const char *file, int line, const char *condition) {
    if (desktop.daemon_ended && !desktop.end_expected) give_up(file, line, "the daemon ended", condition);
    if (limit_reached) give_up(file, line, "the time limit was reached", condition);
    wl_display_flush_clients(desktop.display);
    wl_event_loop_dispatch(desktop.loop, -1);
    wl_display_flush_clients(desktop.display);
}

static int on_limit(void *data) {
    limit_reached = true;
    return 0;
}

static int on_child(int signal, void *data) {
    if (desktop.daemon && waitpid(desktop.daemon, &desktop.wait_status, WNOHANG) == desktop.daemon) desktop.daemon_ended = true;
    return 0;
}

static void make_directories(const char *path) {
    char part[256];
    for (const char *slash = path + 1; (slash = strchr(slash, '/')); slash++) {
        snprintf(part, sizeof part, "%.*s", (int)(slash - path), path);
        CHECK(!mkdir(part, 0700) || errno == EEXIST);
    }
}

void put_file(const char *text, const char *format, ...) {
    char name[128], path[256], temporary[264];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(name, sizeof name, format, arguments);
    va_end(arguments);
    snprintf(path, sizeof path, "%s/%s", desktop.dir, name);
    snprintf(temporary, sizeof temporary, "%s~", path);
    make_directories(path);
    FILE *f = fopen(temporary, "w");
    CHECK(f && fputs(text, f) >= 0 && !fclose(f) && !rename(temporary, path));
}

bool has_file(const char *name) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", desktop.dir, name);
    return !access(path, F_OK);
}

bool daemon_said(const char *text) {
    char path[128], log[16384];
    snprintf(path, sizeof path, "%s/daemon.log", desktop.dir);
    FILE *f = fopen(path, "r");
    if (!f) return false;
    log[fread(log, 1, sizeof log - 1, f)] = 0;
    fclose(f);
    return strstr(log, text);
}

static void destroy(struct wl_client *client, struct wl_resource *resource) { wl_resource_destroy(resource); }

static void on_image_destroyed(struct wl_listener *listener, void *data) {
    struct image *image = wl_container_of(listener, image, destroyed);
    if (image->screen) image->screen->images--;
    free(image);
}

static void count_image(struct screen *s, struct wl_resource *buffer) {
    if (wl_resource_get_destroy_listener(buffer, on_image_destroyed)) return;
    struct image *image = calloc(1, sizeof *image);
    image->screen = s;
    image->destroyed.notify = on_image_destroyed;
    wl_resource_add_destroy_listener(buffer, &image->destroyed);
    s->images++;
}

static void record_frame(struct screen *s, struct wl_resource *resource) {
    struct wl_shm_buffer *buffer = wl_shm_buffer_get(resource);
    if (!buffer) give_up(__FILE__, __LINE__, "a buffer without shared memory", "a frame");
    int w = wl_shm_buffer_get_width(buffer), h = wl_shm_buffer_get_height(buffer), stride = wl_shm_buffer_get_stride(buffer);
    s->picture = realloc(s->picture, (size_t)w * h * 4);
    wl_shm_buffer_begin_access(buffer);
    for (int y = 0; y < h; y++) memcpy(s->picture + (size_t)y * w, (char *)wl_shm_buffer_get_data(buffer) + (size_t)y * stride, (size_t)w * 4);
    wl_shm_buffer_end_access(buffer);
    if (s->frames % 256 == 0) s->frame = realloc(s->frame, (s->frames + 256) * sizeof *s->frame);
    struct frame *f = &s->frame[s->frames++];
    *f = (struct frame){seconds_now(), w, h, {0}};
    memcpy(f->corner, s->picture, sizeof f->corner[0] * (w < CORNER ? w : CORNER));
}

const struct frame *latest(const struct screen *s) {
    static const struct frame none;
    return s->frames ? &s->frame[s->frames - 1] : &none;
}

static void forget_shown_buffer(struct surface *surface) {
    if (surface->shown_buffer) wl_list_remove(&surface->shown_buffer_destroyed.link);
    surface->shown_buffer = NULL;
}

static void on_shown_buffer_destroyed(struct wl_listener *listener, void *data) {
    struct surface *surface = wl_container_of(listener, surface, shown_buffer_destroyed);
    forget_shown_buffer(surface);
}

static void surface_attach(struct wl_client *client, struct wl_resource *resource, struct wl_resource *buffer, int32_t x, int32_t y) {
    struct surface *surface = wl_resource_get_user_data(resource);
    surface->pending_buffer = buffer;
    if (buffer && surface->screen) count_image(surface->screen, buffer);
}

static void ignore_area(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y, int32_t w, int32_t h) {}
static void ignore_region(struct wl_client *client, struct wl_resource *resource, struct wl_resource *region) {}
static void ignore_number(struct wl_client *client, struct wl_resource *resource, int32_t number) {}
static void ignore_unsigned(struct wl_client *client, struct wl_resource *resource, uint32_t number) {}

static void on_callback_destroyed(struct wl_resource *resource) { wl_list_remove(wl_resource_get_link(resource)); }

static void surface_frame(struct wl_client *client, struct wl_resource *resource, uint32_t id) {
    struct surface *surface = wl_resource_get_user_data(resource);
    struct wl_resource *callback = wl_resource_create(client, &wl_callback_interface, 1, id);
    wl_resource_set_implementation(callback, NULL, NULL, on_callback_destroyed);
    wl_list_insert(surface->pending_callbacks.prev, wl_resource_get_link(callback));
}

static void send_callbacks(struct wl_list *callbacks) {
    struct wl_resource *callback, *next;
    wl_resource_for_each_safe(callback, next, callbacks) {
        wl_callback_send_done(callback, (uint32_t)(seconds_now() * 1000));
        wl_resource_destroy(callback);
    }
}

void release_callbacks(struct screen *s) {
    s->holds_callbacks = false;
    send_callbacks(&s->held_callbacks);
}

void answer_callbacks_but_hold_the_next(struct screen *s) { send_callbacks(&s->held_callbacks); }

static void configure(struct surface *surface) {
    if (surface->layer && surface->screen)
        zwlr_layer_surface_v1_send_configure(surface->layer, wl_display_next_serial(desktop.display), surface->screen->logical_w, surface->screen->logical_h);
}

static void surface_commit(struct wl_client *client, struct wl_resource *resource) {
    struct surface *surface = wl_resource_get_user_data(resource);
    struct screen *s = surface->screen;
    if (!surface->configured) {
        CHECK(!surface->pending_buffer);
        configure(surface);
        surface->configured = true;
    }
    if (surface->pending_buffer) {
        if (surface->shown_buffer && surface->shown_buffer != surface->pending_buffer) wl_buffer_send_release(surface->shown_buffer);
        forget_shown_buffer(surface);
        surface->shown_buffer = surface->pending_buffer;
        surface->pending_buffer = NULL;
        surface->shown_buffer_destroyed.notify = on_shown_buffer_destroyed;
        wl_resource_add_destroy_listener(surface->shown_buffer, &surface->shown_buffer_destroyed);
        if (s) record_frame(s, surface->shown_buffer);
    }
    if (s && s->holds_callbacks) {
        wl_list_insert_list(s->held_callbacks.prev, &surface->pending_callbacks);
        wl_list_init(&surface->pending_callbacks);
    } else send_callbacks(&surface->pending_callbacks);
}

static const struct wl_surface_interface surface_requests = {
    .destroy = destroy, .attach = surface_attach, .damage = ignore_area, .frame = surface_frame, .set_opaque_region = ignore_region,
    .set_input_region = ignore_region, .commit = surface_commit, .set_buffer_transform = ignore_number, .set_buffer_scale = ignore_number,
    .damage_buffer = ignore_area};

static void on_surface_destroyed(struct wl_resource *resource) {
    struct surface *surface = wl_resource_get_user_data(resource);
    struct wl_resource *callback, *next;
    wl_resource_for_each_safe(callback, next, &surface->pending_callbacks) wl_resource_destroy(callback);
    forget_shown_buffer(surface);
    if (surface->screen && surface->screen->surface == surface) surface->screen->surface = NULL;
    if (surface->layer) wl_resource_set_user_data(surface->layer, NULL);
    free(surface);
}

static void create_surface(struct wl_client *client, struct wl_resource *compositor, uint32_t id) {
    struct surface *surface = calloc(1, sizeof *surface);
    wl_list_init(&surface->pending_callbacks);
    wl_resource_set_implementation(wl_resource_create(client, &wl_surface_interface, wl_resource_get_version(compositor), id),
                                   &surface_requests, surface, on_surface_destroyed);
}

static const struct wl_region_interface region_requests = {.destroy = destroy, .add = ignore_area, .subtract = ignore_area};

static void create_region(struct wl_client *client, struct wl_resource *compositor, uint32_t id) {
    wl_resource_set_implementation(wl_resource_create(client, &wl_region_interface, 1, id), &region_requests, NULL, NULL);
}

static const struct wl_compositor_interface compositor_requests = {.create_surface = create_surface, .create_region = create_region};

static void set_destination(struct wl_client *client, struct wl_resource *resource, int32_t w, int32_t h) {
    struct wl_resource *surface_resource = wl_resource_get_user_data(resource);
    struct surface *surface = wl_resource_get_user_data(surface_resource);
    if (!surface->screen) return;
    surface->screen->viewport_w = w;
    surface->screen->viewport_h = h;
}

static void ignore_source(struct wl_client *client, struct wl_resource *resource, wl_fixed_t x, wl_fixed_t y, wl_fixed_t w, wl_fixed_t h) {}

static const struct wp_viewport_interface viewport_requests = {.destroy = destroy, .set_source = ignore_source, .set_destination = set_destination};

static void get_viewport(struct wl_client *client, struct wl_resource *viewporter, uint32_t id, struct wl_resource *surface) {
    wl_resource_set_implementation(wl_resource_create(client, &wp_viewport_interface, 1, id), &viewport_requests, surface, NULL);
}

static const struct wp_viewporter_interface viewporter_requests = {.destroy = destroy, .get_viewport = get_viewport};

static void ignore_size(struct wl_client *client, struct wl_resource *resource, uint32_t w, uint32_t h) {}
static const struct zwlr_layer_surface_v1_interface layer_requests = {
    .set_size = ignore_size, .set_anchor = ignore_unsigned, .set_exclusive_zone = ignore_number, .set_margin = ignore_area,
    .set_keyboard_interactivity = ignore_unsigned, .get_popup = ignore_region, .ack_configure = ignore_unsigned, .destroy = destroy,
    .set_layer = ignore_unsigned};

static void on_layer_destroyed(struct wl_resource *resource) {
    struct surface *surface = wl_resource_get_user_data(resource);
    if (surface) surface->layer = NULL;
}

static void get_layer_surface(struct wl_client *client, struct wl_resource *shell, uint32_t id, struct wl_resource *surface_resource,
                              struct wl_resource *output, uint32_t layer, const char *purpose) {
    struct surface *surface = wl_resource_get_user_data(surface_resource);
    CHECK(output && layer == ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND);
    surface->layer = wl_resource_create(client, &zwlr_layer_surface_v1_interface, wl_resource_get_version(shell), id);
    wl_resource_set_implementation(surface->layer, &layer_requests, surface, on_layer_destroyed);
    surface->screen = output ? wl_resource_get_user_data(output) : NULL;
    if (!surface->screen) return;
    CHECK(!surface->screen->surface);
    surface->screen->surface = surface;
    surface->screen->surfaces_created++;
}

static const struct zwlr_layer_shell_v1_interface shell_requests = {.get_layer_surface = get_layer_surface, .destroy = destroy};

static void bind_compositor(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    wl_resource_set_implementation(wl_resource_create(client, &wl_compositor_interface, version, id), &compositor_requests, NULL, NULL);
}

static void bind_viewporter(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    wl_resource_set_implementation(wl_resource_create(client, &wp_viewporter_interface, version, id), &viewporter_requests, NULL, NULL);
}

static void bind_shell(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    wl_resource_set_implementation(wl_resource_create(client, &zwlr_layer_shell_v1_interface, version, id), &shell_requests, NULL, NULL);
}

static const struct wl_output_interface output_requests = {.release = destroy};

static void describe(struct screen *s, struct wl_resource *output) {
    wl_output_send_geometry(output, s->x, s->y, 600, 340, WL_OUTPUT_SUBPIXEL_UNKNOWN, "Fake", "Screen", s->transform);
    wl_output_send_mode(output, WL_OUTPUT_MODE_CURRENT, s->mode_w, s->mode_h, s->refresh_mhz);
    wl_output_send_scale(output, 1);
    wl_output_send_name(output, s->name);
    wl_output_send_done(output);
}

static void on_output_destroyed(struct wl_resource *resource) { wl_list_remove(wl_resource_get_link(resource)); }

static void bind_output(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    struct screen *s = data;
    struct wl_resource *output = wl_resource_create(client, &wl_output_interface, version, id);
    wl_resource_set_implementation(output, &output_requests, s, on_output_destroyed);
    wl_list_insert(&s->resources, wl_resource_get_link(output));
    describe(s, output);
}

struct screen *plug_scaled(const char *name, int w, int h, int logical_w, int logical_h, int transform) {
    struct screen *s = calloc(1, sizeof *s);
    *s = (struct screen){.name = name, .mode_w = w, .mode_h = h, .transform = transform, .logical_w = logical_w, .logical_h = logical_h,
                         .refresh_mhz = REFRESH_MHZ, .desktop_of_kde = "first"};
    wl_list_init(&s->resources);
    wl_list_init(&s->held_callbacks);
    wl_list_insert(desktop.screens.prev, &s->link);
    s->global = wl_global_create(desktop.display, &wl_output_interface, 4, s, bind_output);
    return s;
}

struct screen *plug(const char *name, int w, int h) { return plug_scaled(name, w, h, w, h, WL_OUTPUT_TRANSFORM_NORMAL); }

void unplug(struct screen *s) {
    wl_list_remove(&s->link);
    if (s->surface && s->surface->layer) zwlr_layer_surface_v1_send_closed(s->surface->layer);
    wl_global_remove(s->global);
}

void resize(struct screen *s, int w, int h) {
    s->mode_w = s->logical_w = w;
    s->mode_h = s->logical_h = h;
    struct wl_resource *output;
    wl_resource_for_each(output, &s->resources) describe(s, output);
    if (s->surface) configure(s->surface);
}

static int listen_at(const char *directory, const char *name) {
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    CHECK(snprintf(address.sun_path, sizeof address.sun_path, "%s/%s", directory, name) < (int)sizeof address.sun_path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    CHECK(!bind(fd, (struct sockaddr *)&address, sizeof address) && !listen(fd, 16));
    return fd;
}

static void print_workspace(FILE *to, const char *name, const char *monitor, int windows, bool fullscreen, const char *title) {
    fprintf(to, "{\n    \"id\": 1,\n    \"name\": \"%s\",\n    \"monitor\": \"%s\",\n    \"windows\": %d,\n    \"hasfullscreen\": %s,\n    \"lastwindowtitle\": \"%s\"\n}",
            name, monitor, windows, fullscreen ? "true" : "false", title ? title : "");
}

static void print_answer(FILE *to) {
    struct screen *s;
    const char *comma = "";
    fputs("[", to);
    wl_list_for_each(s, &desktop.screens, link) {
        fprintf(to, "%s{\n    \"id\": 0,\n    \"name\": \"%s\",\n    \"activeWorkspace\": {\n        \"id\": 1,\n        \"name\": \"on %s\"\n    },\n"
                "    \"specialWorkspace\": {\n        \"id\": 0,\n        \"name\": \"%s\"\n    }\n}",
                comma, s->name, s->name, s->special_open ? "special:magic" : "");
        comma = ",";
    }
    fputs("]\n\n\n[", to);
    print_workspace(to, "hidden", "DP-1", 5, true, "vim");
    wl_list_for_each(s, &desktop.screens, link) {
        char name[64];
        snprintf(name, sizeof name, "on %s", s->name);
        fputs(",", to);
        print_workspace(to, name, s->name, s->windows, s->fullscreen, s->title_of_last_window);
        if (!s->special_windows) continue;
        fputs(",", to);
        print_workspace(to, "special:magic", s->name, s->special_windows, false, "music");
    }
    fputs("]", to);
}

static int on_question(int fd, uint32_t mask, void *data) {
    int client = accept4(fd, NULL, NULL, SOCK_CLOEXEC);
    char question[256] = "", *answer;
    size_t size;
    CHECK(recv(client, question, sizeof question, 0) > 0);
    FILE *to = open_memstream(&answer, &size);
    if (desktop.answers_nonsense) fputs("unknown request", to); else print_answer(to);
    fclose(to);
    send(client, answer, size, MSG_NOSIGNAL);
    close(client);
    free(answer);
    desktop.questions++;
    if (desktop.after_answer) desktop.after_answer();
    return 0;
}

static int accept_event_streams(int fd, uint32_t mask, void *data) {
    for (int stream; (stream = accept4(event_socket, NULL, NULL, SOCK_CLOEXEC)) >= 0;) {
        CHECK(desktop.event_streams < MAX_EVENT_STREAMS);
        event_stream[desktop.event_streams++] = stream;
    }
    return 0;
}

void hyprland_event(const char *event) {
    accept_event_streams(event_socket, WL_EVENT_READABLE, NULL);
    for (int i = 0; i < desktop.event_streams; i++)
        if (event_stream[i] >= 0) send(event_stream[i], event, strlen(event), MSG_NOSIGNAL);
}

void hyprland_drop_event_streams(void) {
    for (int i = 0; i < desktop.event_streams; i++) {
        if (event_stream[i] >= 0) close(event_stream[i]);
        event_stream[i] = -1;
    }
}

static void put_lock_file_of_this_process(void) {
    char lock[32];
    snprintf(lock, sizeof lock, "%d\nwayland-0\n", getpid());
    put_file(lock, "hypr/%s/hyprland.lock", INSTANCE);
}

void hyprland_open(void) {
    snprintf(desktop.hyprland_dir, sizeof desktop.hyprland_dir, "%.32s/hypr/%s", desktop.dir, INSTANCE);
    put_lock_file_of_this_process();
    question_socket = listen_at(desktop.hyprland_dir, ".socket.sock");
    event_socket = listen_at(desktop.hyprland_dir, ".socket2.sock");
    CHECK(!fcntl(event_socket, F_SETFL, O_NONBLOCK));
    wl_event_loop_add_fd(desktop.loop, question_socket, WL_EVENT_READABLE, on_question, NULL);
    wl_event_loop_add_fd(desktop.loop, event_socket, WL_EVENT_READABLE, accept_event_streams, NULL);
}

static const char *const desktops_of_kde[] = {"first", "second"};
enum { DESKTOPS_OF_KDE = sizeof desktops_of_kde / sizeof *desktops_of_kde, VERSION_OF_WINDOWS = 17 };
static struct wl_list kde_windows;
static struct wl_resource *kde_manager, *kde_desktop[DESKTOPS_OF_KDE];
static int windows_ever_opened;

static const struct org_kde_plasma_window_interface window_requests = {.destroy = destroy};

static void get_window(struct wl_client *client, struct wl_resource *manager, uint32_t id, const char *name) {
    struct kde_window *window;
    wl_list_for_each(window, &kde_windows, link) {
        if (strcmp(window->id, name)) continue;
        window->resource = wl_resource_create(client, &org_kde_plasma_window_interface, wl_resource_get_version(manager), id);
        wl_resource_set_implementation(window->resource, &window_requests, NULL, NULL);
    }
}

static const struct org_kde_plasma_window_management_interface manager_requests = {.get_window_by_uuid = get_window};

static void bind_windows(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    kde_manager = wl_resource_create(client, &org_kde_plasma_window_management_interface, version, id);
    wl_resource_set_implementation(kde_manager, &manager_requests, NULL, NULL);
}

struct kde_window *kde_open_window(int x, int y, int w, int h, uint32_t state) {
    struct kde_window *window = calloc(1, sizeof *window);
    snprintf(window->id, sizeof window->id, "{%d}", ++windows_ever_opened);
    wl_list_insert(&kde_windows, &window->link);
    WAIT(kde_manager);
    org_kde_plasma_window_management_send_window_with_uuid(kde_manager, windows_ever_opened, window->id);
    WAIT(window->resource);
    org_kde_plasma_window_send_title_changed(window->resource, "vim");
    kde_move(window, x, y, w, h);
    kde_set_state(window, state);
    org_kde_plasma_window_send_initial_state(window->resource);
    return window;
}

void kde_move(struct kde_window *window, int x, int y, int w, int h) { org_kde_plasma_window_send_geometry(window->resource, x, y, w, h); }
void kde_set_state(struct kde_window *window, uint32_t state) { org_kde_plasma_window_send_state_changed(window->resource, state); }
void kde_enter_desktop(struct kde_window *window, const char *name) { org_kde_plasma_window_send_virtual_desktop_entered(window->resource, name); }
void kde_leave_desktop(struct kde_window *window, const char *name) { org_kde_plasma_window_send_virtual_desktop_left(window->resource, name); }
void kde_enter_activity(struct kde_window *window, const char *activity) { org_kde_plasma_window_send_activity_entered(window->resource, activity); }

void kde_close_window(struct kde_window *window) {
    org_kde_plasma_window_send_unmapped(window->resource);
    wl_list_remove(&window->link);
    free(window);
}

void kde_show_only_the_desktop(bool only) { org_kde_plasma_window_management_send_show_desktop_changed(kde_manager, only); }

static void tell_where_it_is_shown(int number) {
    struct wl_resource *resource = kde_desktop[number];
    bool tells_the_monitor = wl_resource_get_version(resource) >= KDE_WITH_A_DESKTOP_PER_MONITOR, shown = false;
    struct screen *s;
    wl_list_for_each(s, &desktop.screens, link) {
        if (strcmp(s->desktop_of_kde, desktops_of_kde[number])) continue;
        shown = true;
        if (tells_the_monitor) org_kde_plasma_virtual_desktop_send_output_entered(resource, s->name);
    }
    if (shown) org_kde_plasma_virtual_desktop_send_activated(resource); else org_kde_plasma_virtual_desktop_send_deactivated(resource);
    org_kde_plasma_virtual_desktop_send_done(resource);
}

void kde_show_desktop(struct screen *s, const char *name) {
    s->desktop_of_kde = name;
    for (int i = 0; i < DESKTOPS_OF_KDE; i++) tell_where_it_is_shown(i);
}

static const struct org_kde_plasma_virtual_desktop_interface no_desktop_requests;

static void get_desktop(struct wl_client *client, struct wl_resource *manager, uint32_t id, const char *name) {
    int number = 0;
    while (strcmp(desktops_of_kde[number], name)) number++;
    kde_desktop[number] = wl_resource_create(client, &org_kde_plasma_virtual_desktop_interface, wl_resource_get_version(manager), id);
    wl_resource_set_implementation(kde_desktop[number], &no_desktop_requests, NULL, NULL);
    org_kde_plasma_virtual_desktop_send_desktop_id(kde_desktop[number], name);
    tell_where_it_is_shown(number);
}

static const struct org_kde_plasma_virtual_desktop_management_interface desktops_requests = {.get_virtual_desktop = get_desktop};

static void bind_desktops(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    struct wl_resource *manager = wl_resource_create(client, &org_kde_plasma_virtual_desktop_management_interface, version, id);
    wl_resource_set_implementation(manager, &desktops_requests, NULL, NULL);
    for (int i = 0; i < DESKTOPS_OF_KDE; i++) org_kde_plasma_virtual_desktop_management_send_desktop_created(manager, desktops_of_kde[i], i);
    org_kde_plasma_virtual_desktop_management_send_done(manager);
}

void kde_open(int version_of_desktops) {
    wl_list_init(&kde_windows);
    wl_global_create(desktop.display, &org_kde_plasma_window_management_interface, VERSION_OF_WINDOWS, NULL, bind_windows);
    wl_global_create(desktop.display, &org_kde_plasma_virtual_desktop_management_interface, version_of_desktops, NULL, bind_desktops);
}

enum { FIXED_HEADER = 16, ANSWER = 2, FAILURE = 3, SIGNAL = 4, NOT_CONNECTED = -1 };
static int bus_socket, bus_client = NOT_CONNECTED;
static struct wl_event_source *bus_source, *bus_client_source;
static char bus_input[8192];
static size_t bus_input_length;
static bool bus_client_is_known;

struct packet { _Alignas(8) char data[512]; size_t length; };

static void put(struct packet *p, const void *data, size_t size, size_t alignment) {
    p->length = (p->length + alignment - 1) / alignment * alignment;
    memcpy(p->data + p->length, data, size);
    p->length += size;
}
static void put_number(struct packet *p, uint32_t value) { put(p, &value, sizeof value, sizeof value); }
static void put_string(struct packet *p, const char *text) {
    put_number(p, strlen(text));
    put(p, text, strlen(text) + 1, 1);
}

static void send_to_daemon(char type, uint32_t answer_to, const char *member, const char *body_type, const struct packet *body) {
    struct packet p = {.data = {'l', type, 1, 1}, .length = FIXED_HEADER};
    if (answer_to) {
        put(&p, "\5\1u", 4, 8);
        put_number(&p, answer_to);
    }
    if (member) {
        put(&p, "\3\1s", 4, 8);
        put_string(&p, member);
    }
    put(&p, "\10\1g", 4, 8);
    char length_of_type = strlen(body_type);
    put(&p, &length_of_type, 1, 1);
    put(&p, body_type, length_of_type + 1, 1);
    uint32_t sizes_and_serial[] = {body->length, 1, p.length - FIXED_HEADER};
    memcpy(p.data + 4, sizes_and_serial, sizeof sizes_and_serial);
    put(&p, body->data, body->length, 8);
    send(bus_client, p.data, p.length, MSG_NOSIGNAL);
}

static void put_scheme(struct packet *body) {
    if (desktop.portal_is_old) put(body, "\1v", 3, 1);
    put(body, "\1u", 3, 1);
    put_number(body, desktop.color_scheme);
}

static void send_signal(const char *member, const char *first, const char *second, const char *third) {
    struct packet body = {0};
    if (bus_client == NOT_CONNECTED) return;
    put_string(&body, first);
    put_string(&body, second);
    if (third) put_string(&body, third); else put_scheme(&body);
    send_to_daemon(SIGNAL, 0, member, third ? "sss" : "ssv", &body);
}

void set_color_scheme(int scheme) {
    desktop.color_scheme = scheme;
    send_signal("SettingChanged", "org.freedesktop.appearance", "color-scheme", NULL);
}

void portal_restart(void) {
    send_signal("NameOwnerChanged", "org.freedesktop.portal.Desktop", ":1.7", "");
    send_signal("NameOwnerChanged", "org.freedesktop.portal.Desktop", "", ":1.8");
}

static void send_text(char type, uint32_t answer_to, const char *member, const char *text) {
    struct packet body = {0};
    put_string(&body, text);
    send_to_daemon(type, answer_to, member, "s", &body);
}

void set_activity(const char *activity) {
    desktop.activity_or_null_without_a_manager = activity;
    send_text(SIGNAL, 0, "CurrentActivityChanged", activity);
}

void activity_manager_starts(const char *activity) {
    desktop.activity_or_null_without_a_manager = activity;
    send_signal("NameOwnerChanged", "org.kde.ActivityManager", "", ":1.9");
}

static void answer_the_question_for_the_activity(uint32_t serial, int flags) {
    enum { ONLY_WHEN_IT_RUNS = 2 };
    const char *activity = desktop.activity_or_null_without_a_manager;
    CHECK(flags & ONLY_WHEN_IT_RUNS);
    if (activity) send_text(ANSWER, serial, NULL, activity); else send_text(FAILURE, serial, NULL, "no such name");
}

static void answer_call(const char *message, size_t length) {
    uint32_t serial;
    memcpy(&serial, message + 8, sizeof serial);
    if (memmem(message, length, "CurrentActivity", 16)) answer_the_question_for_the_activity(serial, message[2]);
    bool reads_one = memmem(message, length, "ReadOne", 8), reads_as_before = memmem(message, length, "\4\0\0\0Read", 9);
    if (!reads_one && !reads_as_before) return;
    CHECK(memmem(message, length, "org.freedesktop.appearance", 27) && memmem(message, length, "color-scheme", 13));
    desktop.questions_to_portal++;
    struct packet body = {0};
    if (desktop.portal_is_silent) return;
    if (reads_one && desktop.portal_is_old) {
        put_string(&body, "No such method");
        send_to_daemon(FAILURE, serial, NULL, "s", &body);
        return;
    }
    put_scheme(&body);
    send_to_daemon(ANSWER, serial, NULL, "v", &body);
}

static void hang_up_on_the_bus(void) {
    if (bus_client == NOT_CONNECTED) return;
    wl_event_source_remove(bus_client_source);
    close(bus_client);
    bus_client = NOT_CONNECTED;
}

static size_t length_of_call(void) {
    uint32_t sizes_and_serial[3];
    if (bus_input_length < FIXED_HEADER) return 0;
    memcpy(sizes_and_serial, bus_input + 4, sizeof sizes_and_serial);
    size_t length = (FIXED_HEADER + sizes_and_serial[2] + 7) / 8 * 8 + sizes_and_serial[0];
    return length <= bus_input_length ? length : 0;
}

static void drop_input(size_t length) {
    bus_input_length -= length;
    memmove(bus_input, bus_input + length, bus_input_length);
}

static int on_bus_input(int fd, uint32_t mask, void *data) {
    static const char end_of_greeting[] = "BEGIN\r\n", welcome[] = "OK 0123456789abcdef0123456789abcdef\r\n";
    ssize_t n = recv(fd, bus_input + bus_input_length, sizeof bus_input - bus_input_length, 0);
    if (n <= 0) {
        hang_up_on_the_bus();
        return 0;
    }
    bus_input_length += n;
    char *end = memmem(bus_input, bus_input_length, end_of_greeting, strlen(end_of_greeting));
    if (!bus_client_is_known && end) {
        CHECK(!memcmp(bus_input, "\0AUTH EXTERNAL ", 15));
        bus_client_is_known = true;
        drop_input(end + strlen(end_of_greeting) - bus_input);
        send(fd, welcome, strlen(welcome), MSG_NOSIGNAL);
    }
    for (size_t length; bus_client_is_known && (length = length_of_call()); drop_input(length)) answer_call(bus_input, length);
    return 0;
}

static int on_bus_connection(int fd, uint32_t mask, void *data) {
    hang_up_on_the_bus();
    bus_client = accept4(fd, NULL, NULL, SOCK_CLOEXEC);
    bus_client_source = wl_event_loop_add_fd(desktop.loop, bus_client, WL_EVENT_READABLE, on_bus_input, NULL);
    bus_input_length = 0;
    bus_client_is_known = false;
    desktop.bus_connections++;
    return 0;
}

void bus_open(void) {
    bus_socket = listen_at(desktop.dir, "bus");
    bus_source = wl_event_loop_add_fd(desktop.loop, bus_socket, WL_EVENT_READABLE, on_bus_connection, NULL);
}

void bus_close(void) {
    char path[128];
    snprintf(path, sizeof path, "%s/bus", desktop.dir);
    hang_up_on_the_bus();
    wl_event_source_remove(bus_source);
    close(bus_socket);
    CHECK(!unlink(path));
}

bool bus_is_connected(void) { return bus_client != NOT_CONNECTED; }

static void take_frames_sent_earlier(void) { wl_event_loop_dispatch(desktop.loop, 0); }

void round_trip(void) {
    int before = desktop.questions;
    hyprland_event("openwindow>>5612,1,kitty,vim\n");
    WAIT(desktop.questions > before);
    take_frames_sent_earlier();
}

void round_trips_for(double seconds) {
    double end = seconds_now() + seconds;
    do round_trip(); while (seconds_now() < end);
}

void set_windows(struct screen *s, int n) {
    s->windows = n;
    round_trip();
}

void desktop_open(void) {
    strcpy(desktop.dir, "/tmp/boardmarked-XXXXXX");
    CHECK(mkdtemp(desktop.dir) != NULL);
    setenv("XDG_RUNTIME_DIR", desktop.dir, 1);
    desktop.display = wl_display_create();
    desktop.loop = wl_display_get_event_loop(desktop.display);
    wl_list_init(&desktop.screens);
    CHECK(!wl_display_add_socket(desktop.display, "wayland-0") && !wl_display_init_shm(desktop.display));
    wl_global_create(desktop.display, &wl_compositor_interface, 4, NULL, bind_compositor);
    wl_global_create(desktop.display, &wp_viewporter_interface, 1, NULL, bind_viewporter);
    wl_global_create(desktop.display, &zwlr_layer_shell_v1_interface, 1, NULL, bind_shell);
    wl_event_loop_add_signal(desktop.loop, SIGCHLD, on_child, NULL);
    limit = wl_event_loop_add_timer(desktop.loop, on_limit, NULL);
    wl_event_source_timer_update(limit, LIMIT_SECONDS * 1000);
}

void desktop_close(void) {
    if (desktop.daemon) {
        kill(desktop.daemon, SIGTERM);
        CHECK(end_of_daemon() == 0);
    }
    if (failures) print_log();
    remove_files();
}

static pid_t spawn_daemon(const char *const *arguments, const char *const *extra_environment) {
    static const char *const none_extra[] = {NULL};
    char path[128], home[96], runtime[96], config[96], data[96], shared[512], search[512];
    const char *argv[16] = {DAEMON}, *environment[32] = {home, runtime, config, data, shared, search, "WAYLAND_DISPLAY=wayland-0",
        "BOARDMARKED_DATA=" BUILD_ROOT, "VK_DRIVER_FILES=" SOFTWARE_VULKAN, "VK_LOADER_LAYERS_DISABLE=~implicit~", "LP_NUM_THREADS=0",
        "MESA_SHADER_CACHE_DIR=" CACHE, "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1", "ASAN_OPTIONS=" ASAN_OPTIONS};
    snprintf(home, sizeof home, "HOME=%s", desktop.dir);
    snprintf(runtime, sizeof runtime, "XDG_RUNTIME_DIR=%s", desktop.dir);
    snprintf(config, sizeof config, "XDG_CONFIG_HOME=%s/config", desktop.dir);
    snprintf(data, sizeof data, "XDG_DATA_HOME=%s/data", desktop.dir);
    snprintf(shared, sizeof shared, "XDG_CACHE_HOME=%s", CACHE);
    snprintf(search, sizeof search, "PATH=%s", getenv("PATH"));
    int variables = 0, words = 1;
    while (environment[variables]) variables++;
    for (const char *const *v = extra_environment ? extra_environment : none_extra; *v; v++) environment[variables++] = *v;
    for (const char *const *a = arguments; *a; a++) argv[words++] = *a;
    snprintf(path, sizeof path, "%s/daemon.log", desktop.dir);
    pid_t test = getpid(), child = fork();
    if (child) return child;
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    if (getppid() != test) _exit(1);
    int log = open(path, O_WRONLY | O_CREAT | O_APPEND, 0600);
    dup2(log, 1);
    dup2(log, 2);
    if (chdir("/")) _exit(1);
    alarm(LIMIT_SECONDS);
    execve(DAEMON, (char *const *)argv, (char *const *)environment);
    _exit(127);
}

void start_daemon_with(const char *const *extra_environment) {
    desktop.daemon_ended = desktop.end_expected = false;
    desktop.daemon = spawn_daemon((const char *const[]){NULL}, extra_environment);
}

void start_daemon(void) { start_daemon_with(NULL); }

int run_daemon(const char *const *arguments) {
    int status;
    pid_t child = spawn_daemon(arguments, NULL);
    CHECK(waitpid(child, &status, 0) == child);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

int end_of_daemon(void) {
    desktop.end_expected = true;
    WAIT(desktop.daemon_ended);
    desktop.daemon = 0;
    return WIFEXITED(desktop.wait_status) ? WEXITSTATUS(desktop.wait_status) : -WTERMSIG(desktop.wait_status);
}

static int on_answer(int fd, uint32_t mask, void *data) {
    struct conversation *c = data;
    ssize_t n = recv(fd, c->text + c->length, sizeof c->text - 1 - c->length, 0);
    if (n > 0) c->length += n;
    c->ended = n <= 0;
    if (c->ended) wl_event_source_fd_update(c->source, 0);
    return 0;
}

struct conversation *say(const char *line) {
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    snprintf(address.sun_path, sizeof address.sun_path, "%s/boardmarked.sock", desktop.dir);
    struct conversation *c = calloc(1, sizeof *c);
    c->fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    CHECK(!connect(c->fd, (struct sockaddr *)&address, sizeof address));
    CHECK(send(c->fd, line, strlen(line), MSG_NOSIGNAL) == (ssize_t)strlen(line) && send(c->fd, "\n", 1, MSG_NOSIGNAL) == 1);
    c->source = wl_event_loop_add_fd(desktop.loop, c->fd, WL_EVENT_READABLE, on_answer, c);
    return c;
}

void hang_up(struct conversation *c) {
    wl_event_source_remove(c->source);
    close(c->fd);
    free(c);
}

const char *request(const char *line) {
    static char answer[sizeof ((struct conversation *)0)->text];
    struct conversation *c = say(line);
    WAIT(c->ended);
    take_frames_sent_earlier();
    strcpy(answer, c->text);
    hang_up(c);
    return answer;
}

const char *field(const char *output, const char *key) {
    static char value[4096];
    char mark[96];
    const char *at = request("status");
    if (output) {
        snprintf(mark, sizeof mark, "{\"name\": \"%s\"", output);
        if (!(at = strstr(at, mark))) return "no such output";
    }
    snprintf(mark, sizeof mark, "\"%s\": ", key);
    if (!(at = strstr(at, mark))) return "no such key";
    at += strlen(mark);
    size_t n = 0;
    if (*at == '"') for (at++; *at && *at != '"' && n < sizeof value - 1; at++) value[n++] = *at == '\\' ? *++at : *at;
    else while (*at && !strchr(",}", *at) && n < sizeof value - 1) value[n++] = *at++;
    value[n] = 0;
    return value;
}
