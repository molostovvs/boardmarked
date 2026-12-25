#include "hyprland.h"
#include <errno.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

bool hypr_find(struct hypr *h, const char *runtime_dir, pid_t compositor) {
    *h = (struct hypr){.events = -1};
    char pattern[256];
    glob_t g;
    if (snprintf(pattern, sizeof pattern, "%s/hypr/*/hyprland.lock", runtime_dir) >= (int)sizeof pattern || glob(pattern, 0, NULL, &g)) return false;
    for (size_t i = 0; i < g.gl_pathc; i++) {
        FILE *f = fopen(g.gl_pathv[i], "r");
        int pid = 0;
        if (f && fscanf(f, "%d", &pid) == 1 && pid == compositor) {
            *strrchr(g.gl_pathv[i], '/') = 0;
            if (snprintf(h->dir, sizeof h->dir, "%s", g.gl_pathv[i]) >= (int)sizeof h->dir) *h->dir = 0;
        }
        if (f) fclose(f);
    }
    globfree(&g);
    return *h->dir;
}

static int open_socket(const struct hypr *h, const char *name) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (!*h->dir || snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", h->dir, name) >= (int)sizeof a.sun_path) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct timeval limit = {.tv_usec = 500000};      // a hanging Hyprland must not hang the daemon
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return -1; }
    return fd;
}

bool hypr_connect(struct hypr *h) { return (h->events = open_socket(h, ".socket2.sock")) >= 0; }

void hypr_disconnect(struct hypr *h) {
    if (h->events >= 0) close(h->events);
    h->events = -1;
}

// These come often, for example with every new title of a terminal, and never change what is covered.
static bool is_noise(const char *event) {
    static const char *const names[] = {"windowtitle", "activewindow", "activelayout", "openlayer", "closelayer", "bell"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (!strncmp(event, names[i], strlen(names[i]))) return true;
    return false;
}

bool hypr_read(struct hypr *h) {
    char b[8192];
    ssize_t n = recv(h->events, b, sizeof b - 1, MSG_DONTWAIT);
    if (n < 0 && errno == EAGAIN) return false;
    if (n <= 0) {
        hypr_disconnect(h);
        return true;
    }
    b[n] = 0;
    // An event that is cut at the end of the buffer does not look like noise, which only costs one question.
    for (char *line = b; line; line = strchr(line, '\n')) {
        line += *line == '\n';
        if (*line && !is_noise(line)) return true;
    }
    return false;
}

char *hypr_ask(const struct hypr *h) {
    static const char question[] = "[[BATCH]]j/monitors;j/workspaces";
    int fd = open_socket(h, ".socket.sock");
    if (fd < 0) return NULL;
    size_t length = 0, size = 16384;
    char *b = malloc(size);
    ssize_t n = send(fd, question, sizeof question - 1, MSG_NOSIGNAL);
    while (n > 0 && (n = read(fd, b + length, size - 1 - length)) > 0)
        if ((length += n) == size - 1) b = realloc(b, size *= 2);
    close(fd);
    b[length] = 0;
    if (n == 0) return b;
    free(b);
    return NULL;
}

static const char *const SPACE = " \t\r\n,:";

// The end of the JSON value at p. NULL when the text ends first.
static const char *skip(const char *p) {
    int depth = 0;
    do {
        p += strspn(p, SPACE);
        if (!*p) return NULL;
        if (*p == '"') {
            for (p++; *p != '"'; p++)
                if (!*p || (*p == '\\' && !*++p)) return NULL;
            p++;
        } else if (strchr("{[", *p)) { depth++; p++; }
        else if (strchr("]}", *p)) { depth--; p++; }
        else p += strcspn(p, " \t\r\n,:{}[]\"");
    } while (depth > 0);
    return p;
}

// The value of a key of the JSON object at p, or NULL.
static const char *member(const char *p, const char *key) {
    size_t n = strlen(key);
    if (!p || *p != '{') return NULL;
    for (p++; p; p = skip(p)) {
        p += strspn(p, SPACE);
        if (*p != '"') return NULL;
        bool found = !strncmp(p + 1, key, n) && p[n + 1] == '"';
        if (!(p = skip(p))) return NULL;
        p += strspn(p, SPACE);
        if (found) return p;
    }
    return NULL;
}

// Two JSON strings as they are written.
static bool same(const char *a, const char *b) {
    const char *end = a && b && *a == '"' ? skip(a) : NULL;
    return end && !strncmp(a, b, end - a);
}

enum cover hypr_cover(const char *answer, const char *monitor, bool settings_open) {
    char name[256];
    snprintf(name, sizeof name, "\"%s\"", monitor);
    const char *monitors = strchr(answer, '['), *workspaces = monitors ? skip(monitors) : NULL;
    if (!workspaces || !(workspaces = strchr(workspaces, '[')) || !skip(workspaces)) return COVER_UNKNOWN;
    const char *shown[2] = {0};      // the names of the workspace and of the open special workspace
    for (const char *m = monitors + 1; *(m += strspn(m, SPACE)) == '{'; m = skip(m))
        if (same(name, member(m, "name"))) {
            shown[0] = member(member(m, "activeWorkspace"), "name");
            shown[1] = member(member(m, "specialWorkspace"), "name");
        }
    if (!shown[0]) return COVER_UNKNOWN;
    enum cover cover = COVER_NONE;
    for (const char *w = workspaces + 1; *(w += strspn(w, SPACE)) == '{'; w = skip(w)) {
        const char *windows = member(w, "windows"), *full = member(w, "hasfullscreen");
        if (!windows || !full) return COVER_UNKNOWN;
        if (!same(member(w, "name"), shown[0]) && !same(member(w, "name"), shown[1])) continue;
        bool only_settings = settings_open && atoi(windows) == 1 && same("\"boardmarked\"", member(w, "lastwindowtitle"));
        if (atoi(windows) > 0 && !only_settings && cover < COVER_WINDOW) cover = COVER_WINDOW;
        if (*full == 't') cover = COVER_FULLSCREEN;
    }
    return cover;
}
