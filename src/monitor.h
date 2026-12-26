#pragma once
#include "config.h"
#include "hyprland.h"
#include "kde.h"
#include "playlist.h"
#include "vk.h"
#include "watch.h"
#include <wayland-client.h>

extern struct desktop {
    struct wl_display *display;
    struct wl_compositor *compositor;
    struct zwlr_layer_shell_v1 *shell;
    struct wp_viewporter *viewporter_or_null;
    struct config config;
    bool paused_by_request;
    bool light_theme;
    double theme_changed_at;
    int event_scene_has_opened;
} desktop;

enum { TIMED_FRAMES_TO_REMEMBER = 64 };
struct gpu_ms_spread { double p50, p95, max; };

struct monitor {
    struct monitor *next_monitor;
    uint32_t global_id;
    struct wl_output *output;
    char name[64];
    int mode_w, mode_h, transform;
    int seen_w, seen_h;
    int x, y;
    double refresh;
    bool needs_apply;

    bool enabled;
    enum pause pause;
    double fps, speed, every;
    struct playlist list;
    enum cover cover;

    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    uint32_t logical_w, logical_h;
    bool area_changed;
    struct wl_callback *frame_callback;
    double asked_for_callback_at;
    bool ignored_by_compositor;
    struct output out;
    bool has_images, images_have_wrong_size, out_of_memory;
    double last_frame_at;
    double way_to_light;

    struct scene *scene;
    struct scene_info declared, configured;
    char name_on_screen[PATH_MAX], name_tried[PATH_MAX], dir_tried[PATH_MAX];
    struct opening *opening, *opened_and_waiting;
    bool waits_until_another_scene_has_opened;
    int failures_in_a_row;
    bool scene_files_changed;
    char error[4096], settings_error[512];
    bool may_become_too_slow, is_too_slow;
    double slow_since;

    double animation_seconds;
    int64_t frames_of_scene;
    bool needs_a_frame, next_frame_keeps_the_time;
    double next_frame_at, keep_images_until;
    double gpu_ms_of_closed_images;
    double gpu_ms_of_timed_frames[TIMED_FRAMES_TO_REMEMBER];
    unsigned timed_frames;

    bool counts_time_to_next_scene;
    double counts_since, counted_before;
};

extern struct monitor *monitors;

struct monitor *monitor_add(struct wl_registry *registry, uint32_t global_id, uint32_t version);
void monitor_remove(struct monitor *m);
void monitor_apply(struct monitor *m);
void monitor_step(struct monitor *m, int by);
bool monitor_show(struct monitor *m, const char *name);
void monitor_take_opened_scenes(void);
bool monitor_any_opens_a_scene(void);
void monitor_watch(struct monitor *m, struct watcher *w);

double monitor_update(struct monitor *m, double now, bool *waits_for_compositor);
bool monitor_visible(const struct monitor *m);
const char *monitor_state(const struct monitor *m);
double monitor_rate(const struct monitor *m);
const char *monitor_error(const struct monitor *m);
double monitor_gpu_ms(struct monitor *m);
bool monitor_gpu_ms_spread(const struct monitor *m, struct gpu_ms_spread *spread);
