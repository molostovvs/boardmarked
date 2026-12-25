#pragma once
#include <stdbool.h>

struct watcher {
    int fd;
    struct watch { int wd; char *name; bool *changed; bool from_before_begin; } *list;
    int count;
};

void watch_open(struct watcher *w);
void watch_begin(struct watcher *w);
void watch_file(struct watcher *w, const char *path, bool *becomes_true_on_a_change);
void watch_directory(struct watcher *w, const char *path, bool *becomes_true_on_a_change);
void watch_end(struct watcher *w);
void watch_read(struct watcher *w);
