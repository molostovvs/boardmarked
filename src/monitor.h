// One monitor: its background surface, the scene on it, and when the next frame is due.
#pragma once
#include "config.h"
#include "hyprland.h"
#include "vk.h"
#include "watch.h"
#include <wayland-client.h>

// What all monitors share. main.c fills it.
extern struct desktop {
    struct wl_display *display;
    struct wl_compositor *compositor;
    struct zwlr_layer_shell_v1 *shell;
    struct wp_viewporter *viewporter;          // may be NULL
    struct config config;
    bool paused;                               // by request
    int loaded;                                // an eventfd: a scene has finished opening, call monitor_finish
} desktop;

struct playlist {
    char **scenes;                             // as in struct monitor_settings
    int *order, count, at;                     // order[at] is the scene to show
    bool shuffle;
};

struct monitor {
    struct monitor *next_monitor;
    uint32_t id;                               // of the global
    struct wl_output *output;
    char name[64];
    int w, h;                                  // pixels, as the user sees them
    double refresh;
    int mode_w, mode_h, transform;
    bool fresh;                                // new or changed: needs monitor_apply

    // the settings that apply here
    bool enabled;
    enum pause pause;
    double fps, speed, every;
    struct playlist list;
    enum cover cover;

    struct wl_surface *surface;                // NULL: this monitor is left alone
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    uint32_t logical_w, logical_h;             // 0 until the compositor has said it
    struct wl_callback *shown;                 // comes when the compositor wants a new frame
    bool asleep;                               // the compositor has not wanted a frame for a while
    struct output out;
    bool open;                                 // `out` has images
    bool misfit;                               // of another size than they should be
    bool out_of_memory;                        // the last try to open the images failed
    double drawn;                              // when the last frame was

    struct scene *scene;
    struct scene_info declared, info;          // as in scene.toml, and with the values of the user
    char on_screen[PATH_MAX], tried[PATH_MAX], tried_dir[PATH_MAX];   // names from the config
    struct opening *opening, *ready;           // a scene that a thread opens, and one that waits for its turn
    bool again;                                // open the scene of the list again when the thread is done
    int failures;                              // scenes of the list that failed in a row
    bool changed;                              // files of the scene changed
    char error[4096];

    double seconds;                            // animation time
    int64_t frames;
    bool dirty;                                // draw one frame even when nothing moves
    bool between_ticks;                        // the next frame shows a change and does not move the animation
    double next;                               // when the next frame is due
    double keep;                               // keep the images until then, because more changes may follow
    double gpu_ms;                             // of the last frame before the images were closed

    bool counting;                             // the time until the next scene of the list
    double since, counted;
};

extern struct monitor *monitors;

struct monitor *monitor_add(struct wl_registry *registry, uint32_t id, uint32_t version);
void monitor_remove(struct monitor *m);
// Takes over the config. `reopen`: also when the scene is still the same one.
void monitor_apply(struct monitor *m, bool reopen);
void monitor_step(struct monitor *m, int by);  // to another scene of the list
bool monitor_show(struct monitor *m, const char *name);
void monitor_finish(void);
bool monitor_busy(void);                       // a scene is opening
void monitor_watch(struct monitor *m, struct watcher *w);

// Draws and frees what is due. Returns when it has to be called again without an event. Sets `*events` when the
// monitor waits for the compositor.
double monitor_update(struct monitor *m, double now, bool *events);
bool monitor_visible(const struct monitor *m);  // not covered, as far as `pause` cares
const char *monitor_state(const struct monitor *m);
double monitor_rate(const struct monitor *m);  // frames per second, 0: still
const char *monitor_error(const struct monitor *m);
double monitor_gpu_ms(struct monitor *m);      // -1: not known
