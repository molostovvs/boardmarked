// Notices when files change, also through symlinks, renames, and files or directories that do not exist yet.
#pragma once
#include <stdbool.h>

struct watcher {
    int fd;                          // inotify: call watch_read when it is readable
    struct watch { int wd; char *name; bool *changed; bool old; } *list;
    int count;
};

void watch_open(struct watcher *w);

// What to watch can change with every event, so name it again after each one: begin, then the paths, then end. Do it
// before you read the files, or a change in between is lost. `*changed` becomes true on a change.
void watch_begin(struct watcher *w);
void watch_file(struct watcher *w, const char *path, bool *changed);
void watch_directory(struct watcher *w, const char *path, bool *changed);      // the files in it and below it
void watch_end(struct watcher *w);

void watch_read(struct watcher *w);
