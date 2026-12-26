#pragma once
#include "check.h"
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <wayland-server.h>

enum { CORNER = 8 };

struct frame {
    double arrived_seconds;
    int w, h;
    uint32_t corner[CORNER];
};

struct screen {
    struct wl_list link;
    const char *name;
    int mode_w, mode_h, transform, logical_w, logical_h, refresh_mhz;
    struct wl_global *global;
    struct wl_list resources;

    int windows, special_windows;
    bool special_open, fullscreen;
    const char *title_of_last_window;

    struct surface *surface;
    int surfaces_created;
    int viewport_w, viewport_h;
    bool holds_callbacks;
    struct wl_list held_callbacks;
    int images;

    int frames;
    struct frame *frame;
    uint32_t *picture;
};

extern struct desktop {
    char dir[64], hyprland_dir[108];
    struct wl_display *display;
    struct wl_event_loop *loop;
    struct wl_list screens;

    int questions;
    int event_streams;
    bool answers_nonsense;
    void (*after_answer)(void);

    int color_scheme;
    bool portal_is_old, portal_is_silent;
    int bus_connections, questions_to_portal;

    pid_t daemon;
    bool daemon_ended, end_expected;
    int wait_status;
} desktop;

#define WAIT(condition) do { while (!(condition)) desktop_turn(__FILE__, __LINE__, #condition); } while (0)
void desktop_turn(const char *file, int line, const char *condition);
double seconds_now(void);

void desktop_open(void);
void desktop_close(void);
void put_file(const char *text, const char *format, ...) __attribute__((format(printf, 2, 3)));
bool has_file(const char *name);
bool daemon_said(const char *text);

struct screen *plug_scaled(const char *name, int w, int h, int logical_w, int logical_h, int transform);
struct screen *plug(const char *name, int w, int h);
void unplug(struct screen *s);
void resize(struct screen *s, int w, int h);
void release_callbacks(struct screen *s);
const struct frame *latest(const struct screen *s);

void hyprland_open(void);
void hyprland_event(const char *event);
void hyprland_drop_event_streams(void);
void bus_open(void);
void bus_close(void);
bool bus_is_connected(void);
void set_color_scheme(int scheme);
void portal_restart(void);
void set_windows(struct screen *s, int n);
void round_trip(void);
void round_trips_for(double seconds);

void start_daemon(void);
void start_daemon_with(const char *const *extra_environment);
int run_daemon(const char *const *arguments);
int end_of_daemon(void);
struct conversation {
    int fd;
    struct wl_event_source *source;
    char text[16384];
    size_t length;
    bool ended;
};
struct conversation *say(const char *line);
void hang_up(struct conversation *c);
const char *request(const char *line);
const char *field(const char *output, const char *key);
