#include "monitor.h"
#include "cost.h"
#include "crash.h"
#include <malloc.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <time.h>
#include "viewporter-client-protocol.h"
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace

struct desktop desktop;
struct monitor *monitors;

static const double SECONDS_TO_KEEP_IMAGES_FOR_MORE_CHANGES = 1;
static const double FRAMES_PER_SECOND_OF_CHANGES = 30;
static const double SECONDS_BETWEEN_TRIES_FOR_MEMORY = 5;
static const double SECONDS_FROM_THEME_TO_THEME = 1;
static const double SECONDS_A_SCENE_MAY_BE_TOO_SLOW = 3;
static const double SECONDS_BETWEEN_FRAMES_THAT_ARE_ALL_TIMED = 0.1;
enum { NOT_SLOW = -1 };
static const double SECONDS_UNTIL_IGNORED_BY_COMPOSITOR = 0.5;

static double seconds_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static void close_images(struct monitor *m) {
    if (!m->has_images) return;
    m->gpu_ms_of_closed_images = monitor_gpu_ms(m);
    vk_close_output(&m->out);
    scene_stop(m->scene);
    m->has_images = false;
}

static void image_size(const struct monitor *m, uint32_t *w, uint32_t *h) {
    bool compositor_can_scale = m->viewport;
    *w = compositor_can_scale ? fmax(1, round(m->seen_w * m->configured.scale)) : m->logical_w;
    *h = compositor_can_scale ? fmax(1, round(m->seen_h * m->configured.scale)) : m->logical_h;
}

static enough_memory open_images(struct monitor *m) {
    uint32_t w, h;
    image_size(m, &w, &h);
    if (m->viewport) wp_viewport_set_destination(m->viewport, m->logical_w, m->logical_h);
    if (!vk_open_output(&m->out, w, h)) return false;
    scene_start(m->scene, &m->out);
    if (m->scene->out_of_memory) {
        vk_close_output(&m->out);
        return false;
    }
    m->has_images = true;
    m->slow_since = NOT_SLOW;
    if (m->images_have_wrong_size) m->timed_frames = 0;
    m->images_have_wrong_size = false;
    return true;
}

static void on_configure(void *data, struct zwlr_layer_surface_v1 *layer, uint32_t serial, uint32_t w, uint32_t h) {
    struct monitor *m = data;
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    if (m->logical_w == w && m->logical_h == h) return;
    m->logical_w = w;
    m->logical_h = h;
    m->needs_a_frame = m->images_have_wrong_size = m->area_changed = true;
}

static void forget_callback(struct monitor *m) {
    if (m->frame_callback) wl_callback_destroy(m->frame_callback);
    m->frame_callback = NULL;
}

static void destroy_surface(struct monitor *m) {
    if (!m->surface) return;
    close_images(m);
    vk_destroy_surface(m->out.surface);
    forget_callback(m);
    if (m->viewport) wp_viewport_destroy(m->viewport);
    zwlr_layer_surface_v1_destroy(m->layer);
    wl_surface_destroy(m->surface);
    m->viewport = NULL;
    m->surface = NULL;
    m->logical_w = m->logical_h = 0;
}

static void on_closed(void *data, struct zwlr_layer_surface_v1 *layer) { destroy_surface(data); }
static const struct zwlr_layer_surface_v1_listener layer_listener = {on_configure, on_closed};

static void create_surface(struct monitor *m) {
    m->surface = wl_compositor_create_surface(desktop.compositor);
    m->layer = zwlr_layer_shell_v1_get_layer_surface(desktop.shell, m->surface, m->output, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "wallpaper");
    zwlr_layer_surface_v1_set_anchor(m->layer, 15);
    zwlr_layer_surface_v1_set_exclusive_zone(m->layer, -1);
    zwlr_layer_surface_v1_add_listener(m->layer, &layer_listener, m);
    if (desktop.viewporter_or_null) m->viewport = wp_viewporter_get_viewport(desktop.viewporter_or_null, m->surface);
    struct wl_region *none = wl_compositor_create_region(desktop.compositor), *all = wl_compositor_create_region(desktop.compositor);
    wl_region_add(all, 0, 0, 1 << 20, 1 << 20);
    wl_surface_set_input_region(m->surface, none);
    wl_surface_set_opaque_region(m->surface, all);
    wl_region_destroy(none);
    wl_region_destroy(all);
    wl_surface_commit(m->surface);
    m->out = (struct output){.surface = vk_surface(desktop.display, m->surface)};
    m->needs_a_frame = true;
    m->ignored_by_compositor = false;
}

static double ignored_from(const struct monitor *m) { return m->asked_for_callback_at + SECONDS_UNTIL_IGNORED_BY_COMPOSITOR; }

static void ask_for_callback(struct monitor *m, double now);

static void ask_again_without_a_frame(struct monitor *m, double now) {
    ask_for_callback(m, now);
    wl_surface_damage(m->surface, 0, 0, 1, 1);
    wl_surface_commit(m->surface);
}

static void on_callback(void *data, struct wl_callback *callback, uint32_t time) {
    struct monitor *m = data;
    double now = seconds_now();
    wl_callback_destroy(callback);
    m->frame_callback = NULL;
    bool may_still_be_hidden = m->ignored_by_compositor && now >= ignored_from(m);
    if (may_still_be_hidden) ask_again_without_a_frame(m, now);
    else m->ignored_by_compositor = false;
}
static const struct wl_callback_listener callback_listener = {on_callback};

static void ask_for_callback(struct monitor *m, double now) {
    m->asked_for_callback_at = now;
    m->frame_callback = wl_surface_frame(m->surface);
    wl_callback_add_listener(m->frame_callback, &callback_listener, m);
}

static void on_geometry(void *data, struct wl_output *o, int x, int y, int width_mm, int height_mm, int subpixel, const char *make, const char *model, int transform) {
    struct monitor *m = data;
    m->transform = transform;
    m->x = x;
    m->y = y;
    m->area_changed = true;
}

static void on_mode(void *data, struct wl_output *o, uint32_t flags, int w, int h, int refresh) {
    struct monitor *m = data;
    if (!(flags & WL_OUTPUT_MODE_CURRENT)) return;
    m->mode_w = w;
    m->mode_h = h;
    m->refresh = refresh / 1000.0;
}

static void on_done(void *data, struct wl_output *o) {
    struct monitor *m = data;
    bool turned = m->transform & 1;
    int w = turned ? m->mode_h : m->mode_w, h = turned ? m->mode_w : m->mode_h;
    if (w != m->seen_w || h != m->seen_h) m->needs_a_frame = m->images_have_wrong_size = true;
    m->seen_w = w;
    m->seen_h = h;
    m->needs_apply = true;
}

static void on_scale(void *data, struct wl_output *o, int factor) {}
static void on_name(void *data, struct wl_output *o, const char *name) {
    struct monitor *m = data;
    snprintf(m->name, sizeof m->name, "%s", name);
}
static void on_description(void *data, struct wl_output *o, const char *description) {}
static const struct wl_output_listener output_listener = {on_geometry, on_mode, on_done, on_scale, on_name, on_description};

struct monitor *monitor_add(struct wl_registry *registry, uint32_t id, uint32_t version) {
    struct monitor *m = calloc(1, sizeof *m), **end = &monitors;
    m->global_id = id;
    m->gpu_ms_of_closed_images = GPU_TIME_UNKNOWN;
    m->cover = COVER_UNKNOWN;
    snprintf(m->name, sizeof m->name, "output-%u", id);
    m->output = wl_registry_bind(registry, id, &wl_output_interface, version < 4 ? version : 4);
    wl_output_add_listener(m->output, &output_listener, m);
    while (*end) end = &(*end)->next_monitor;
    return *end = m;
}

struct opening {
    struct opening *next;
    struct monitor *monitor_or_null_when_abandoned;
    char name[PATH_MAX];
    bool is_fallback, is_shipped;
    struct scene_info declared, configured;
    struct scene *scene;
    char error[4096];
    atomic_bool done;
};
static struct opening *openings;
enum { MOST_ABANDONED_OPENINGS = 2 };

static void *open_scene(void *data) {
    struct opening *o = data;
    struct crash_handler_stack stack;
    crash_enter_thread(&stack);
    o->is_shipped = scene_is_shipped(&o->configured);
    o->scene = scene_open(&o->configured, o->error, sizeof o->error);
    crash_leave_thread();
    o->done = true;
    eventfd_write(desktop.event_scene_has_opened, 1);
    return NULL;
}

static const char *chosen(const struct monitor *m) {
    return m->list.count ? playlist_chosen(&m->list) : "terrain";
}

static size_t add_suspect(char *names, size_t size, size_t length, const char *name) {
    if (!*name || !strcmp(name, "terrain") || length >= size) return length;
    return length + snprintf(names + length, size - length, "%s\n", name);
}

static void name_suspects(void) {
    char names[8192] = "";
    size_t n = 0;
    for (const struct monitor *m = monitors; m; m = m->next_monitor) {
        n = add_suspect(names, sizeof names, n, m->name_on_screen);
        if (m->opened_and_waiting) n = add_suspect(names, sizeof names, n, m->opened_and_waiting->name);
    }
    for (const struct opening *o = openings; o; o = o->next) n = add_suspect(names, sizeof names, n, o->name);
    crash_name_suspects(names);
}

static void abandon_opening(struct monitor *m) {
    if (m->opening) m->opening->monitor_or_null_when_abandoned = NULL;
    m->opening = NULL;
    m->waits_until_another_scene_has_opened = false;
}

static bool may_open_another(const struct monitor *m) {
    int abandoned = m->opening ? 1 : 0;
    for (const struct opening *o = openings; o; o = o->next) abandoned += !o->monitor_or_null_when_abandoned;
    return abandoned <= MOST_ABANDONED_OPENINGS;
}

static bool begin_opening(struct monitor *m, const char *name, bool is_fallback) {
    struct opening *o = calloc(1, sizeof *o);
    o->monitor_or_null_when_abandoned = m;
    o->is_fallback = is_fallback;
    snprintf(o->name, sizeof o->name, "%s", name);
    bool ok = scene_find(name, &o->declared, o->error, sizeof o->error);
    if (!is_fallback) snprintf(m->dir_tried, sizeof m->dir_tried, "%s", o->declared.dir);
    o->configured = o->declared;
    if (ok) config_scene(&desktop.config, &o->configured, NULL, 0);
    if (ok && crash_blames(name)) {
        snprintf(o->error, sizeof o->error, "%s: the daemon or the graphics driver crashed with this scene; `boardmarked use %s` tries it again", name, name);
        ok = false;
    }
    pthread_t thread;
    if (ok && pthread_create(&thread, NULL, open_scene, o)) {
        snprintf(o->error, sizeof o->error, "%s: cannot start a thread", name);
        ok = false;
    }
    if (!ok) {
        snprintf(m->error, sizeof m->error, "%s", o->error);
        fprintf(stderr, "%s: %s\n", m->name, m->error);
        free(o);
        return false;
    }
    pthread_detach(thread);
    o->next = openings;
    openings = o;
    m->opening = o;
    name_suspects();
    return true;
}

static void open_chosen(struct monitor *m) {
    m->waits_until_another_scene_has_opened = !may_open_another(m);
    if (m->waits_until_another_scene_has_opened) {
        snprintf(m->name_tried, sizeof m->name_tried, "%s", chosen(m));
        return;
    }
    abandon_opening(m);
    if (!m->failures_in_a_row) *m->error = 0;
    while (m->failures_in_a_row <= m->list.count) {
        bool all_failed = m->failures_in_a_row == m->list.count;
        if (all_failed && m->scene) return;
        const char *name = all_failed ? "terrain" : chosen(m);
        if (!all_failed) snprintf(m->name_tried, sizeof m->name_tried, "%s", name);
        if (begin_opening(m, name, all_failed)) return;
        m->failures_in_a_row++;
        if (m->failures_in_a_row < m->list.count) playlist_move(&m->list, 1);
    }
}

static void configure(struct monitor *m, const struct scene_info *info) {
    if (!memcmp(info, &m->configured, sizeof *info)) return;
    if (info->scale != m->configured.scale) m->images_have_wrong_size = true;
    m->configured = *info;
    scene_configure(m->scene, info);
    m->needs_a_frame = true;
    m->keep_images_until = seconds_now() + SECONDS_TO_KEEP_IMAGES_FOR_MORE_CHANGES;
}

static void apply_settings_of_scene(struct monitor *m) {
    if (!m->scene) return;
    struct scene_info info = m->declared;
    char error[sizeof m->settings_error] = "config.toml: ";
    size_t n = strlen(error);
    if (config_scene(&desktop.config, &info, error + n, sizeof error - n)) *error = 0;
    if (*error && strcmp(error, m->settings_error)) fprintf(stderr, "%s: %s\n", m->name, error);
    strcpy(m->settings_error, error);
    configure(m, &info);
    double fps = config_fps(&desktop.config, m->name, &m->declared);
    if (fps != m->fps) m->next_frame_at = 0;
    m->fps = fps;
    m->speed = config_speed(&desktop.config, m->configured.id);
}

static void throw_away(struct opening *o) {
    if (o->scene) scene_close(o->scene);
    free(o);
}

static void drop_waiting_scene(struct monitor *m) {
    if (m->opened_and_waiting) throw_away(m->opened_and_waiting);
    m->opened_and_waiting = NULL;
}

static void drop_scene(struct monitor *m) {
    if (!m->scene) return;
    close_images(m);
    m->gpu_ms_of_closed_images = GPU_TIME_UNKNOWN;
    m->timed_frames = 0;
    scene_close(m->scene);
    m->scene = NULL;
    *m->name_on_screen = *m->settings_error = 0;
    m->is_too_slow = false;
}

static void drop_all_scenes(struct monitor *m) {
    abandon_opening(m);
    drop_waiting_scene(m);
    drop_scene(m);
    name_suspects();
}

static void go_on_after_failure(struct monitor *m) {
    fprintf(stderr, "%s: %s\n", m->name, m->error);
    if (++m->failures_in_a_row < m->list.count) playlist_move(&m->list, 1);
    open_chosen(m);
}

static void go_on_after_failed_opening(struct monitor *m, struct opening *failed) {
    snprintf(m->error, sizeof m->error, "%s", failed->error);
    throw_away(failed);
    go_on_after_failure(m);
}

static bool is_same_scene_as_on_screen(const struct monitor *m, const struct opening *o) { return m->scene && !strcmp(m->name_on_screen, o->name); }

static bool opened_scene_stops_the_desktop(struct monitor *m) {
    struct opening *o = m->opened_and_waiting;
    if (o->is_shipped) return false;
    int n = snprintf(o->error, sizeof o->error, "%s: ", o->name);
    uint32_t w = fmax(1, round(m->seen_w * o->configured.scale)), h = fmax(1, round(m->seen_h * o->configured.scale));
    for (int light = 0; light < 2; light++) {
        struct moment first = {is_same_scene_as_on_screen(m, o) ? m->animation_seconds : 0, 0, 30, 0, light};
        if (stops_the_desktop(o->scene, w, h, &first, o->error + n, sizeof o->error - n)) return true;
    }
    return false;
}

static void give_free_memory_back(void) { malloc_trim(0); }

static void show_opened_scene(struct monitor *m) {
    struct opening *o = m->opened_and_waiting;
    m->opened_and_waiting = NULL;
    bool edited = is_same_scene_as_on_screen(m, o);
    drop_scene(m);
    m->scene = o->scene;
    m->declared = o->declared;
    m->configured = o->configured;
    snprintf(m->name_on_screen, sizeof m->name_on_screen, "%s", o->name);
    if (!edited) m->animation_seconds = 0;
    m->frames_of_scene = 0;
    if (!o->is_fallback) m->failures_in_a_row = 0;
    m->may_become_too_slow = !o->is_shipped;
    m->needs_a_frame = true;
    m->next_frame_at = 0;
    m->keep_images_until = seconds_now() + SECONDS_TO_KEEP_IMAGES_FOR_MORE_CHANGES;
    apply_settings_of_scene(m);
    free(o);
    give_free_memory_back();
    name_suspects();
    fprintf(stderr, "%s: %s\n", m->name, m->name_on_screen);
}

void monitor_take_opened_scenes(void) {
    eventfd_read(desktop.event_scene_has_opened, &(eventfd_t){0});
    for (struct opening **at = &openings; *at;) {
        struct opening *o = *at;
        if (!o->done) { at = &o->next; continue; }
        *at = o->next;
        struct monitor *m = o->monitor_or_null_when_abandoned;
        if (m) m->opening = NULL;
        if (!m || m->waits_until_another_scene_has_opened) throw_away(o);
        else if (o->scene) {
            drop_waiting_scene(m);
            m->opened_and_waiting = o;
        } else go_on_after_failed_opening(m, o);
    }
    for (struct monitor *m = monitors; m; m = m->next_monitor)
        if (m->waits_until_another_scene_has_opened) open_chosen(m);
    name_suspects();
}

bool monitor_any_opens_a_scene(void) {
    for (const struct monitor *m = monitors; m; m = m->next_monitor)
        if (m->opening || m->opened_and_waiting || m->waits_until_another_scene_has_opened) return true;
    return false;
}

static void start_chosen(struct monitor *m) {
    m->failures_in_a_row = 0;
    m->counted_before = 0;
    m->counts_since = seconds_now();
    open_chosen(m);
}

void monitor_step(struct monitor *m, int by) {
    if (!m->enabled || m->list.count < 2) return;
    playlist_move(&m->list, by);
    start_chosen(m);
}

bool monitor_show(struct monitor *m, const char *name) {
    if (!m->enabled || !playlist_choose(&m->list, name)) return false;
    start_chosen(m);
    return true;
}

bool monitor_visible(const struct monitor *m) {
    return !m->ignored_by_compositor && !(m->pause == PAUSE_COVERED && m->cover > COVER_NONE) && !(m->pause == PAUSE_FULLSCREEN && m->cover == COVER_FULLSCREEN);
}

static double move_when_time_has_come(struct monitor *m, double now) {
    bool counting = m->list.count > 1 && m->every > 0 && m->scene && monitor_visible(m) && !desktop.paused_by_request;
    if (m->counts_time_to_next_scene && !counting) m->counted_before += now - m->counts_since;
    if (counting && !m->counts_time_to_next_scene) m->counts_since = now;
    m->counts_time_to_next_scene = counting;
    if (!counting) return INFINITY;
    if (now >= m->counts_since + m->every - m->counted_before) monitor_step(m, 1);
    return m->counts_since + m->every - m->counted_before;
}

static void stay_with_scene_on_screen(struct monitor *m) {
    abandon_opening(m);
    drop_waiting_scene(m);
    *m->error = 0;
    snprintf(m->name_tried, sizeof m->name_tried, "%s", m->name_on_screen);
}

void monitor_apply(struct monitor *m) {
    bool is_described = m->seen_w;
    if (!is_described) return;
    struct monitor_settings s = config_monitor(&desktop.config, m->name);
    m->needs_apply = false;
    playlist_replace(&m->list, s.scenes, s.shuffle, m->name_on_screen);
    m->every = s.every;
    m->pause = s.pause;
    m->enabled = s.enabled;
    bool reopen = m->scene_files_changed || m->failures_in_a_row;
    m->scene_files_changed = false;
    if (!m->enabled) {
        destroy_surface(m);
        drop_all_scenes(m);
        m->failures_in_a_row = 0;
        *m->name_tried = *m->error = 0;
        return;
    }
    if (!m->surface) create_surface(m);
    if (reopen || strcmp(chosen(m), m->name_tried)) {
        m->failures_in_a_row = 0;
        if (reopen || strcmp(chosen(m), m->name_on_screen)) open_chosen(m);
        else stay_with_scene_on_screen(m);
    }
    apply_settings_of_scene(m);
}

void monitor_remove(struct monitor *m) {
    struct monitor **at = &monitors;
    while (*at != m) at = &(*at)->next_monitor;
    *at = m->next_monitor;
    destroy_surface(m);
    drop_all_scenes(m);
    playlist_free(&m->list);
    if (wl_output_get_version(m->output) >= WL_OUTPUT_RELEASE_SINCE_VERSION) wl_output_release(m->output);
    else wl_output_destroy(m->output);
    free(m);
}

void monitor_watch(struct monitor *m, struct watcher *w) {
    if (m->scene) watch_directory(w, m->configured.dir, &m->scene_files_changed);
    if (*m->dir_tried && (!m->scene || strcmp(m->dir_tried, m->configured.dir))) watch_directory(w, m->dir_tried, &m->scene_files_changed);
}

double monitor_rate(const struct monitor *m) { return m->refresh > 0 ? fmin(m->fps, m->refresh) : m->fps; }

static double common_tick_after(double now, double rate) { return (floor(now * rate + 1e-6) + 1) / rate; }

static bool is_moving(const struct monitor *m) { return m->scene && monitor_rate(m) > 0 && monitor_visible(m) && !desktop.paused_by_request; }

static const char OUT_OF_MEMORY[] = "not enough GPU memory for the wallpaper, the last picture stays";

static void remember_gpu_ms(struct monitor *m) {
    double ms = vk_new_gpu_ms_without_still_passes(&m->out);
    if (ms != GPU_TIME_UNKNOWN) m->gpu_ms_of_timed_frames[m->timed_frames++ % TIMED_FRAMES_TO_REMEMBER] = ms;
}

static void look_whether_scene_became_too_slow(struct monitor *m, double now) {
    double ms = vk_gpu_ms(&m->out);
    if (ms == GPU_TIME_UNKNOWN) return;
    if (ms <= longest_draw_ms()) m->slow_since = NOT_SLOW;
    else if (m->slow_since == NOT_SLOW) m->slow_since = now;
    else if (now - m->slow_since > SECONDS_A_SCENE_MAY_BE_TOO_SLOW) {
        m->is_too_slow = true;
        snprintf(m->error, sizeof m->error, "%s: too slow: at iTime = %.1f a frame took %.0f ms", m->configured.id, m->animation_seconds, ms);
    }
}

static bool shows_the_theme(const struct monitor *m) { return m->way_to_light == desktop.light_theme; }

static void go_on_to_the_theme(struct monitor *m, double now, bool moving) {
    bool is_first_frame = !m->last_frame_at;
    double way = fmax(0, now - fmax(m->last_frame_at, desktop.theme_changed_at)) / SECONDS_FROM_THEME_TO_THEME;
    if (is_first_frame || !moving) way = 1;
    m->way_to_light = desktop.light_theme ? fmin(1, m->way_to_light + way) : fmax(0, m->way_to_light - way);
}

static double with_soft_start_and_end(double way) { return way * way * (3 - 2 * way); }

static void draw(struct monitor *m, double now, bool moving) {
    if (!m->has_images) {
        bool was_out_of_memory = m->out_of_memory;
        m->out_of_memory = !open_images(m);
        if (m->out_of_memory) {
            m->next_frame_at = now + SECONDS_BETWEEN_TRIES_FOR_MEMORY;
            if (!was_out_of_memory) fprintf(stderr, "%s: %s\n", m->name, OUT_OF_MEMORY);
            return;
        }
    }
    double rate = monitor_rate(m);
    m->next_frame_at = common_tick_after(now, moving ? rate : FRAMES_PER_SECOND_OF_CHANGES);
    int image = vk_acquire(&m->out);
    if (image == NO_IMAGE) return;
    remember_gpu_ms(m);
    if (m->may_become_too_slow) look_whether_scene_became_too_slow(m, now);
    bool frames_come_slowly = now - m->last_frame_at > SECONDS_BETWEEN_FRAMES_THAT_ARE_ALL_TIMED;
    double rate_for_shaders = rate > 0 ? rate : 30, usual_step = m->speed / rate_for_shaders;
    double step = moving && m->frames_of_scene && !m->next_frame_keeps_the_time ? usual_step : 0;
    double step_for_shaders = m->scene->needs_previous_frames ? step : usual_step;
    m->next_frame_keeps_the_time = false;
    m->animation_seconds += step;
    go_on_to_the_theme(m, now, moving);
    m->last_frame_at = now;
    ask_for_callback(m, now);
    scene_draw(m->scene, image, &(struct moment){m->animation_seconds, step_for_shaders, rate_for_shaders, m->frames_of_scene++, with_soft_start_and_end(m->way_to_light)});
    vk_submit(&m->out, image, frames_come_slowly);
    m->needs_a_frame = m->out.out_of_date;
    bool compositor_sets_the_pace = moving && m->refresh > 0 && rate >= m->refresh * 0.98;
    if (compositor_sets_the_pace) m->next_frame_at = now;
}

static bool last_frame_may_not_be_on_screen(const struct monitor *m, double now) { return m->frame_callback && now < ignored_from(m); }
static void forget_callback_that_was_never_committed(struct monitor *m) { forget_callback(m); }

double monitor_update(struct monitor *m, double now, bool *waits_for_compositor) {
    double rotation = move_when_time_has_come(m, now);
    if (m->scene && !shows_the_theme(m)) m->needs_a_frame = true;
    if (m->has_images && m->out.out_of_date) {
        close_images(m);
        forget_callback_that_was_never_committed(m);
    }
    bool moving = is_moving(m);
    if (m->has_images && (m->opened_and_waiting || m->is_too_slow || m->images_have_wrong_size || m->out.suboptimal || m->ignored_by_compositor || (!moving && !m->needs_a_frame && now >= m->keep_images_until))) {
        if (last_frame_may_not_be_on_screen(m, now)) {
            *waits_for_compositor = true;
            return ignored_from(m);
        }
        close_images(m);
    }
    if (m->is_too_slow) {
        drop_scene(m);
        if (!m->opened_and_waiting) go_on_after_failure(m);
        moving = is_moving(m);
    }
    if (m->opened_and_waiting) {
        if (opened_scene_stops_the_desktop(m)) {
            struct opening *slow = m->opened_and_waiting;
            m->opened_and_waiting = NULL;
            go_on_after_failed_opening(m, slow);
        } else show_opened_scene(m);
        moving = is_moving(m);
    }
    if (!m->scene || !m->logical_w) return rotation;

    if (moving && m->needs_a_frame && !m->out_of_memory && m->next_frame_at > now + 3 / FRAMES_PER_SECOND_OF_CHANGES) {
        m->next_frame_at = common_tick_after(now, FRAMES_PER_SECOND_OF_CHANGES);
        m->next_frame_keeps_the_time = true;
    }
    if (!moving && !m->needs_a_frame) m->next_frame_at = 0;
    else if (now >= m->next_frame_at && !m->frame_callback) draw(m, now, moving);
    if (!moving && !m->needs_a_frame) return m->has_images ? fmin(rotation, m->keep_images_until) : rotation;
    if (now < m->next_frame_at) return fmin(rotation, m->next_frame_at);
    *waits_for_compositor = true;
    if (!m->has_images) return INFINITY;
    m->ignored_by_compositor = now >= ignored_from(m);
    return m->ignored_by_compositor ? now : fmin(rotation, ignored_from(m));
}

const char *monitor_state(const struct monitor *m) {
    return !m->enabled ? "disabled" : desktop.paused_by_request ? "paused" : !(m->fps > 0) && m->scene ? "still" : monitor_visible(m) ? "running" : "covered";
}

const char *monitor_error(const struct monitor *m) { return *m->error ? m->error : m->out_of_memory ? OUT_OF_MEMORY : m->settings_error; }

double monitor_gpu_ms(struct monitor *m) {
    double ms = m->has_images ? vk_gpu_ms(&m->out) : GPU_TIME_UNKNOWN;
    return ms == GPU_TIME_UNKNOWN ? m->gpu_ms_of_closed_images : ms;
}

static int by_value(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return (d > 0) - (d < 0); }

bool monitor_gpu_ms_spread(const struct monitor *m, struct gpu_ms_spread *spread) {
    double ms[TIMED_FRAMES_TO_REMEMBER];
    int n = m->timed_frames < TIMED_FRAMES_TO_REMEMBER ? m->timed_frames : TIMED_FRAMES_TO_REMEMBER;
    if (!n) return false;
    memcpy(ms, m->gpu_ms_of_timed_frames, n * sizeof *ms);
    qsort(ms, n, sizeof *ms, by_value);
    *spread = (struct gpu_ms_spread){ms[(n - 1) / 2], ms[(n * 95 + 99) / 100 - 1], ms[n - 1]};
    return true;
}
