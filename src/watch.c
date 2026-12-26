#include "watch.h"
#include "vk.h"
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

enum { GONE = IN_DELETE_SELF | IN_MOVE_SELF,
       DIRECTORY_LEVELS = 5, MOST_DIRECTORIES_AND_LINKS = 100, MOST_LINKS_IN_A_PATH = 40,
       MASK = IN_CREATE | IN_CLOSE_WRITE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE | GONE | IN_ONLYDIR };

void watch_open(struct watcher *w) {
    *w = (struct watcher){.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC)};
    if (w->fd < 0) die("inotify does not work: too many instances?");
}

void watch_begin(struct watcher *w) {
    for (int i = 0; i < w->count; i++) w->list[i].from_before_begin = true;
}

static const char *const EVERY_FILE = NULL;

static void add(struct watcher *w, const char *directory, const char *name, bool *changed) {
    int wd = inotify_add_watch(w->fd, directory, MASK);
    if (wd < 0) return;
    w->list = realloc(w->list, (w->count + 1) * sizeof *w->list);
    w->list[w->count++] = (struct watch){wd, name ? strdup(name) : NULL, changed, false};
}

void watch_file(struct watcher *w, const char *path, bool *changed) {
    char at[PATH_MAX] = "/", rest[PATH_MAX], next[PATH_MAX + NAME_MAX + 2], target[PATH_MAX], joined[2 * PATH_MAX];
    if (snprintf(rest, sizeof rest, "%s", path) >= (int)sizeof rest) return;
    for (int links = 0; links < MOST_LINKS_IN_A_PATH;) {
        char *name = rest + strspn(rest, "/"), *end = name + strcspn(name, "/");
        if (!*name) return;
        char *after = *end ? end + 1 : end;
        *end = 0;
        snprintf(next, sizeof next, "%s/%s", at, name);
        struct stat st;
        bool missing = lstat(next, &st);
        if (missing || !S_ISDIR(st.st_mode)) add(w, at, name, changed);
        bool appeared_before_the_watch = missing && !lstat(next, &st);
        if (missing && !appeared_before_the_watch) return;
        if (S_ISLNK(st.st_mode)) {
            ssize_t n = readlink(next, target, sizeof target - 1);
            if (n < 0) return;
            target[n] = 0;
            if (*target == '/') strcpy(at, "/");
            snprintf(joined, sizeof joined, "%s/%s", target, after);
            links++;
        } else {
            if (!S_ISDIR(st.st_mode) || snprintf(at, sizeof at, "%s", next) >= (int)sizeof at) return;
            snprintf(joined, sizeof joined, "%s", after);
        }
        if (snprintf(rest, sizeof rest, "%s", joined) >= (int)sizeof rest) return;
    }
}

static bool is_directory(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

static void watch_levels(struct watcher *w, const char *path, int levels, int *left, bool *changed) {
    watch_file(w, path, changed);
    add(w, path, EVERY_FILE, changed);
    DIR *d = opendir(path);
    char file[PATH_MAX + NAME_MAX + 2];
    for (struct dirent *e; d && *left > 0 && (e = readdir(d));) {
        if (*e->d_name == '.' || e->d_type == DT_REG) continue;
        snprintf(file, sizeof file, "%s/%s", path, e->d_name);
        if (levels > 1 && is_directory(file)) {
            (*left)--;
            watch_levels(w, file, levels - 1, left, changed);
        } else if (e->d_type == DT_LNK) {
            (*left)--;
            watch_file(w, file, changed);
        }
    }
    if (d) closedir(d);
}

void watch_directory(struct watcher *w, const char *path, bool *changed) { watch_levels(w, path, DIRECTORY_LEVELS, &(int){MOST_DIRECTORIES_AND_LINKS}, changed); }

void watch_end(struct watcher *w) {
    int kept = 0;
    for (int i = 0; i < w->count; i++) {
        struct watch *old = &w->list[i];
        if (!old->from_before_begin) { w->list[kept++] = *old; continue; }
        bool used = false;
        for (int k = 0; k < w->count; k++) used |= k != i && w->list[k].wd == old->wd && (!w->list[k].from_before_begin || k > i);
        if (!used) inotify_rm_watch(w->fd, old->wd);
        free(old->name);
    }
    w->count = kept;
}

static bool is_helper_file_of_an_editor(const char *name) {
    bool is_hidden = *name == '.', is_backup = *name && name[strlen(name) - 1] == '~';
    return is_hidden || is_backup;
}

static void event(struct watcher *w, const struct inotify_event *e) {
    for (int i = 0; i < w->count; i++) {
        const struct watch *t = &w->list[i];
        if (e->mask & IN_Q_OVERFLOW) { *t->changed = true; continue; }
        if (e->wd != t->wd) continue;
        const char *name = e->len ? e->name : "";
        bool is_new_content = e->mask & (IN_CLOSE_WRITE | IN_MOVED_TO), is_new_directory = e->mask & IN_CREATE && e->mask & IN_ISDIR;
        if (e->mask & (GONE | IN_IGNORED)) *t->changed = true;
        else if (t->name) *t->changed |= !strcmp(name, t->name);
        else *t->changed |= (is_new_content || is_new_directory) && !is_helper_file_of_an_editor(name);
    }
}

void watch_read(struct watcher *w) {
    _Alignas(struct inotify_event) char b[4096];
    ssize_t n;
    while ((n = read(w->fd, b, sizeof b)) > 0)
        for (char *p = b; p < b + n; p += sizeof(struct inotify_event) + ((struct inotify_event *)p)->len)
            event(w, (struct inotify_event *)p);
}
