#include "monitor.h"
#include "crash.h"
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

static const double LINGER = 1;      // seconds to keep the images after a change of settings: a slider sends many
static const double RATE_OF_CHANGES = 30;   // frames per second that show changes of the settings
static const double MEMORY_RETRY = 5;   // seconds until the next try to open images that found no memory
static const double PATIENCE = 1;    // seconds without interest from the compositor until the images go

static double seconds_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

// ---- images

static void close_images(struct monitor *m) {
    if (!m->open) return;
    m->gpu_ms = monitor_gpu_ms(m);
    vk_close_output(&m->out);
    m->scene->type->stop(m->scene);
    m->open = false;
}

static void image_size(const struct monitor *m, uint32_t *w, uint32_t *h) {
    // Without a viewport the compositor takes one pixel for each unit of its layout.
    *w = m->viewport ? fmax(1, round(m->w * m->info.scale)) : m->logical_w;
    *h = m->viewport ? fmax(1, round(m->h * m->info.scale)) : m->logical_h;
}

static bool open_images(struct monitor *m) {
    uint32_t w, h;
    image_size(m, &w, &h);
    if (m->viewport) wp_viewport_set_destination(m->viewport, m->logical_w, m->logical_h);
    if (!vk_open_output(&m->out, w, h)) return false;
    m->scene->type->start(m->scene, &m->out);
    if (m->scene->out_of_memory) {
        vk_close_output(&m->out);
        return false;
    }
    m->open = true;
    m->misfit = false;
    return true;
}

// ---- surface

static void on_configure(void *data, struct zwlr_layer_surface_v1 *layer, uint32_t serial, uint32_t w, uint32_t h) {
    struct monitor *m = data;
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    if (m->logical_w == w && m->logical_h == h) return;
    m->logical_w = w;
    m->logical_h = h;
    m->dirty = m->misfit = true;
}

static void forget_callback(struct monitor *m) {
    if (m->shown) wl_callback_destroy(m->shown);
    m->shown = NULL;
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
    if (desktop.viewporter) m->viewport = wp_viewporter_get_viewport(desktop.viewporter, m->surface);
    struct wl_region *none = wl_compositor_create_region(desktop.compositor), *all = wl_compositor_create_region(desktop.compositor);
    wl_region_add(all, 0, 0, 1 << 20, 1 << 20);
    wl_surface_set_input_region(m->surface, none);
    wl_surface_set_opaque_region(m->surface, all);
    wl_region_destroy(none);
    wl_region_destroy(all);
    wl_surface_commit(m->surface);
    m->out = (struct output){.surface = vk_surface(desktop.display, m->surface)};
    m->dirty = true;                 // also when covered, so that the monitor is never without a picture
    m->asleep = false;
}

static void on_shown(void *data, struct wl_callback *callback, uint32_t time) {
    struct monitor *m = data;
    wl_callback_destroy(callback);
    m->shown = NULL;
    m->asleep = false;
}
static const struct wl_callback_listener shown_listener = {on_shown};

// ---- output

static void on_geometry(void *data, struct wl_output *o, int x, int y, int width_mm, int height_mm, int subpixel, const char *make, const char *model, int transform) {
    ((struct monitor *)data)->transform = transform;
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
    if (w != m->w || h != m->h) m->dirty = m->misfit = true;
    m->w = w;
    m->h = h;
    m->fresh = true;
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
    m->id = id;
    m->gpu_ms = -1;
    m->cover = COVER_UNKNOWN;
    snprintf(m->name, sizeof m->name, "output-%u", id);
    m->output = wl_registry_bind(registry, id, &wl_output_interface, version < 4 ? version : 4);
    wl_output_add_listener(m->output, &output_listener, m);
    while (*end) end = &(*end)->next_monitor;
    return *end = m;
}

// ---- opening scenes

struct opening {
    struct opening *next;
    struct monitor *monitor;         // NULL: nobody wants the scene any more
    char name[PATH_MAX];
    bool is_fallback;
    struct scene_info declared, info;
    struct scene *scene;
    char error[4096];
    atomic_bool done;
};
static struct opening *openings;
enum { MOST_ABANDONED_OPENINGS = 2 };

static const struct scene_type *engine(const char *name) {
    static const struct scene_type *const engines[] = {&terrain_scene, &shader_scene};
    for (size_t i = 0; i < sizeof engines / sizeof *engines; i++)
        if (!strcmp(engines[i]->engine, name)) return engines[i];
    return NULL;
}

static void *open_scene(void *data) {
    struct opening *o = data;
    struct crash_handler_stack stack;
    crash_enter_thread(&stack);
    o->scene = engine(o->info.engine)->open(&o->info, o->error, sizeof o->error);
    crash_leave_thread();
    o->done = true;
    eventfd_write(desktop.loaded, 1);
    return NULL;
}

static bool user_values(struct scene_info *info, char *error, size_t size) {
    if (!config_scene(&desktop.config, info, error, size)) return false;
    if (!strcmp(info->engine, "terrain")) info->scale = 1;     // its lines are one pixel wide
    return true;
}

static const char *chosen(const struct monitor *m) {
    return m->list.count ? m->list.scenes[m->list.order[m->list.at]] : "terrain";
}

static size_t add_suspect(char *names, size_t size, size_t length, const char *name) {
    if (!*name || !strcmp(name, "terrain") || length >= size) return length;
    return length + snprintf(names + length, size - length, "%s\n", name);
}

static void name_suspects(void) {
    char names[8192] = "";
    size_t n = 0;
    for (const struct monitor *m = monitors; m; m = m->next_monitor) {
        n = add_suspect(names, sizeof names, n, m->on_screen);
        if (m->ready) n = add_suspect(names, sizeof names, n, m->ready->name);
    }
    for (const struct opening *o = openings; o; o = o->next) n = add_suspect(names, sizeof names, n, o->name);
    crash_name_suspects(names);
}

static void abandon_opening(struct monitor *m) {
    if (m->opening) m->opening->monitor = NULL;
    m->opening = NULL;
    m->again = false;
}

static bool may_abandon_opening(void) {
    int abandoned = 0;
    for (const struct opening *o = openings; o; o = o->next) abandoned += !o->monitor;
    return abandoned < MOST_ABANDONED_OPENINGS;
}

// Lets a thread open a scene. Returns false with m->error when that cannot work.
static bool begin(struct monitor *m, const char *name, bool is_fallback) {
    struct opening *o = calloc(1, sizeof *o);
    o->monitor = m;
    o->is_fallback = is_fallback;
    snprintf(o->name, sizeof o->name, "%s", name);
    bool ok = scene_find(name, &o->declared, o->error, sizeof o->error);
    if (!is_fallback) snprintf(m->tried_dir, sizeof m->tried_dir, "%s", o->declared.dir);
    o->info = o->declared;
    ok = ok && user_values(&o->info, o->error, sizeof o->error);
    if (ok && !engine(o->info.engine)) {
        snprintf(o->error, sizeof o->error, "%s: this program has no engine \"%s\"", name, o->info.engine);
        ok = false;
    }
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

static void move_in_list(struct playlist *l, int by);

// Opens the chosen scene, or the next one of the list that can be opened.
static void load(struct monitor *m) {
    if (m->opening && !may_abandon_opening()) { m->again = true; return; }
    abandon_opening(m);
    if (!m->failures) *m->error = 0;
    while (m->failures <= m->list.count) {
        // After the whole list has failed, something has to be on the screen.
        bool last = m->failures == m->list.count;
        if (last && m->scene) return;
        const char *name = last ? "terrain" : chosen(m);
        if (!last) snprintf(m->tried, sizeof m->tried, "%s", name);
        if (begin(m, name, last)) return;
        m->failures++;
        if (m->failures < m->list.count) move_in_list(&m->list, 1);
    }
}

static void configure(struct monitor *m, const struct scene_info *info) {
    if (!memcmp(info, &m->info, sizeof *info)) return;
    if (info->scale != m->info.scale) m->misfit = true;
    m->info = *info;
    m->scene->type->configure(m->scene, info);
    m->dirty = true;
    m->keep = seconds_now() + LINGER;
}

// Takes over the settings of the scene on screen.
static void apply_scene(struct monitor *m) {
    if (!m->scene) return;
    struct scene_info info = m->declared;
    char ignored[256];               // the config was checked against a newer scene.toml, which will be opened soon
    if (user_values(&info, ignored, sizeof ignored)) configure(m, &info);
    double fps = config_fps(&desktop.config, m->name, &m->declared);
    if (fps != m->fps) m->next = 0;
    m->fps = fps;
    m->speed = config_speed(&desktop.config, m->info.id);
}

static void throw_away(struct opening *o) {
    if (o->scene) o->scene->type->close(o->scene);
    free(o);
}

static void drop_ready_scene(struct monitor *m) {
    if (m->ready) throw_away(m->ready);
    m->ready = NULL;
}

static void drop_scene(struct monitor *m) {
    if (!m->scene) return;
    close_images(m);
    m->gpu_ms = -1;
    m->scene->type->close(m->scene);
    m->scene = NULL;
    *m->on_screen = 0;
}

static void drop_all_scenes(struct monitor *m) {
    abandon_opening(m);
    drop_ready_scene(m);
    drop_scene(m);
    name_suspects();
}

// Puts the scene that has finished opening on the screen. The images are closed.
static void swap(struct monitor *m) {
    struct opening *o = m->ready;
    m->ready = NULL;
    bool edited = m->scene && !strcmp(m->on_screen, o->name);
    drop_scene(m);
    m->scene = o->scene;
    m->declared = o->declared;
    m->info = o->info;
    snprintf(m->on_screen, sizeof m->on_screen, "%s", o->name);
    if (!edited) m->seconds = 0;
    m->frames = 0;
    if (!o->is_fallback) m->failures = 0;
    m->dirty = true;
    m->next = 0;
    m->keep = seconds_now() + LINGER;
    apply_scene(m);
    free(o);
    name_suspects();
    fprintf(stderr, "%s: %s\n", m->name, m->on_screen);
}

void monitor_finish(void) {
    eventfd_read(desktop.loaded, &(eventfd_t){0});
    for (struct opening **at = &openings; *at;) {
        struct opening *o = *at;
        if (!o->done) { at = &o->next; continue; }
        *at = o->next;
        struct monitor *m = o->monitor;
        if (m) m->opening = NULL;
        if (!m) throw_away(o);
        else if (m->again) {
            throw_away(o);
            load(m);
        } else if (o->scene) {
            drop_ready_scene(m);
            m->ready = o;
        } else {
            snprintf(m->error, sizeof m->error, "%s", o->error);
            fprintf(stderr, "%s: %s\n", m->name, m->error);
            free(o);
            if (++m->failures < m->list.count) move_in_list(&m->list, 1);
            load(m);
        }
    }
    name_suspects();
}

bool monitor_busy(void) {
    for (const struct monitor *m = monitors; m; m = m->next_monitor)
        if (m->opening || m->ready) return true;
    return false;
}

// ---- playlist

static void shuffle(struct playlist *l) {
    for (int i = l->count - 1; i > 0; i--) {
        int k = arc4random_uniform(i + 1), t = l->order[i];
        l->order[i] = l->order[k];
        l->order[k] = t;
    }
}

static void move_in_list(struct playlist *l, int by) {
    if (!l->count) return;
    l->at += by;
    if (l->at < 0) l->at = l->count - 1;
    if (l->at < l->count) return;
    l->at = 0;
    if (!l->shuffle || l->count < 2) return;
    int last = l->order[l->count - 1];
    do shuffle(l); while (*l->order == last);
}

static void free_list(struct playlist *l) {
    for (char **s = l->scenes; s && *s; s++) free(*s);
    free(l->scenes);
    free(l->order);
}

// Goes on at the scene on screen when the new list has it. Takes over `scenes`.
static void set_list(struct playlist *l, char **scenes, bool random, const char *on_screen) {
    struct playlist new = {.scenes = scenes, .shuffle = random};
    while (scenes[new.count]) new.count++;
    bool same = new.count == l->count && random == l->shuffle;
    for (int i = 0; same && i < new.count; i++) same = !strcmp(scenes[i], l->scenes[i]);
    if (same && l->scenes) { free_list(&new); return; }
    new.order = calloc(new.count + 1, sizeof *new.order);
    for (int i = 0; i < new.count; i++) new.order[i] = i;
    if (random) shuffle(&new);
    for (int i = 0; i < new.count; i++)
        if (!strcmp(scenes[new.order[i]], on_screen)) { new.at = i; break; }
    free_list(l);
    *l = new;
}

static void start_chosen(struct monitor *m) {
    m->failures = 0;
    m->counted = 0;
    m->since = seconds_now();
    load(m);
}

void monitor_step(struct monitor *m, int by) {
    if (!m->enabled || m->list.count < 2) return;
    move_in_list(&m->list, by);
    start_chosen(m);
}

bool monitor_show(struct monitor *m, const char *name) {
    for (int i = 0; m->enabled && i < m->list.count; i++)
        if (!strcmp(m->list.scenes[m->list.order[i]], name)) {
            m->list.at = i;
            start_chosen(m);
            return true;
        }
    return false;
}

bool monitor_visible(const struct monitor *m) {
    return !m->asleep && !(m->pause == PAUSE_COVERED && m->cover > COVER_NONE) && !(m->pause == PAUSE_FULLSCREEN && m->cover == COVER_FULLSCREEN);
}

// Shows the next scene of the list when its time has come. Returns when that will be; only visible time counts.
static double rotate(struct monitor *m, double now) {
    bool counting = m->list.count > 1 && m->every > 0 && m->scene && monitor_visible(m) && !desktop.paused;
    if (m->counting && !counting) m->counted += now - m->since;
    if (counting && !m->counting) m->since = now;
    m->counting = counting;
    if (!counting) return INFINITY;
    if (now >= m->since + m->every - m->counted) monitor_step(m, 1);
    return m->since + m->every - m->counted;
}

// ---- settings

void monitor_apply(struct monitor *m, bool reopen) {
    if (!m->w) return;               // the compositor has not described it yet
    struct monitor_settings s = config_monitor(&desktop.config, m->name);
    m->fresh = false;
    set_list(&m->list, s.scenes, s.shuffle, m->on_screen);
    m->every = s.every;
    m->pause = s.pause;
    m->enabled = s.enabled;
    reopen |= m->changed || m->failures;
    m->changed = false;
    if (!m->enabled) {
        destroy_surface(m);
        drop_all_scenes(m);
        m->failures = 0;
        *m->tried = *m->error = 0;
        return;
    }
    if (!m->surface) create_surface(m);
    if (reopen || strcmp(chosen(m), m->tried)) {
        m->failures = 0;
        if (reopen || strcmp(chosen(m), m->on_screen)) load(m);
        else {                       // back to the scene on screen, before another one was ready
            abandon_opening(m);
            drop_ready_scene(m);
            *m->error = 0;
            snprintf(m->tried, sizeof m->tried, "%s", m->on_screen);
        }
    }
    apply_scene(m);
}

void monitor_remove(struct monitor *m) {
    struct monitor **at = &monitors;
    while (*at != m) at = &(*at)->next_monitor;
    *at = m->next_monitor;
    destroy_surface(m);
    drop_all_scenes(m);
    free_list(&m->list);
    if (wl_output_get_version(m->output) >= WL_OUTPUT_RELEASE_SINCE_VERSION) wl_output_release(m->output);
    else wl_output_destroy(m->output);
    free(m);
}

void monitor_watch(struct monitor *m, struct watcher *w) {
    if (m->scene) watch_directory(w, m->info.dir, &m->changed);
    if (*m->tried_dir && (!m->scene || strcmp(m->tried_dir, m->info.dir))) watch_directory(w, m->tried_dir, &m->changed);
}

// ---- drawing

double monitor_rate(const struct monitor *m) { return m->refresh > 0 ? fmin(m->fps, m->refresh) : m->fps; }

// Ticks are multiples of the period, so that monitors with the same rate wake the daemon up together.
static double tick_after(double now, double rate) { return (floor(now * rate + 1e-6) + 1) / rate; }

static bool is_moving(const struct monitor *m) { return m->scene && monitor_rate(m) > 0 && monitor_visible(m) && !desktop.paused; }

static const char OUT_OF_MEMORY[] = "not enough GPU memory for the wallpaper, the last picture stays";

static void draw(struct monitor *m, double now, bool moving) {
    if (!m->open) {
        bool was_out_of_memory = m->out_of_memory;
        m->out_of_memory = !open_images(m);
        if (m->out_of_memory) {
            m->next = now + MEMORY_RETRY;
            if (!was_out_of_memory) fprintf(stderr, "%s: %s\n", m->name, OUT_OF_MEMORY);
            return;
        }
    }
    double rate = monitor_rate(m);
    m->next = tick_after(now, moving ? rate : RATE_OF_CHANGES);
    int image = vk_acquire(&m->out);
    if (image < 0) return;
    // Time comes from the frames, so a wallpaper that was hidden goes on where it stopped.
    double step = moving && m->frames && !m->between_ticks ? m->speed / rate : 0;
    m->between_ticks = false;
    m->seconds += step;
    m->drawn = now;
    m->shown = wl_surface_frame(m->surface);
    wl_callback_add_listener(m->shown, &shown_listener, m);
    m->scene->type->frame(m->scene, image, &(struct moment){m->seconds, step, rate > 0 ? rate : 30, m->frames++});
    vk_submit(&m->out, image);
    m->dirty = m->out.out_of_date;
    // At the full rate of the monitor, the compositor sets the pace.
    if (moving && m->refresh > 0 && rate >= m->refresh * 0.98) m->next = now;
}

double monitor_update(struct monitor *m, double now, bool *events) {
    double rotation = rotate(m, now);
    if (m->open && m->out.out_of_date) {
        close_images(m);
        forget_callback(m);          // a present that failed never committed it
    }
    bool moving = is_moving(m);
    if (m->open && (m->ready || m->misfit || m->out.suboptimal || m->asleep || (!moving && !m->dirty && now >= m->keep))) {
        // Hyprland 0.57 can stop updating the surface for good when a new swapchain replaces one whose last frame is not
        // on the screen yet.
        if (m->shown && now < m->drawn + PATIENCE) {
            *events = true;
            return m->drawn + PATIENCE;
        }
        close_images(m);
    }
    if (m->ready) {
        swap(m);
        moving = is_moving(m);
    }
    if (!m->scene || !m->logical_w) return rotation;

    if (moving && m->dirty && !m->out_of_memory && m->next > now + 3 / RATE_OF_CHANGES) {
        m->next = tick_after(now, RATE_OF_CHANGES);
        m->between_ticks = true;
    }
    if (!moving && !m->dirty) m->next = 0;
    else if (now >= m->next && !m->shown) draw(m, now, moving);
    if (!moving && !m->dirty) return m->open ? fmin(rotation, m->keep) : rotation;
    if (now < m->next) return fmin(rotation, m->next);
    *events = true;                  // the frame is due, but the compositor has not shown the last one yet
    if (!m->open) return INFINITY;
    m->asleep = now >= m->drawn + PATIENCE;
    return m->asleep ? now : fmin(rotation, m->drawn + PATIENCE);
}

const char *monitor_state(const struct monitor *m) {
    return !m->enabled ? "disabled" : desktop.paused ? "paused" : !(m->fps > 0) && m->scene ? "still" : monitor_visible(m) ? "running" : "covered";
}

const char *monitor_error(const struct monitor *m) { return !*m->error && m->out_of_memory ? OUT_OF_MEMORY : m->error; }

double monitor_gpu_ms(struct monitor *m) {
    double ms = m->open ? vk_gpu_ms(&m->out) : -1;
    return ms < 0 ? m->gpu_ms : ms;
}
