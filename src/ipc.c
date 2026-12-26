#define _GNU_SOURCE
#include "ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <unistd.h>

enum { SECONDS_TO_SEND_A_REQUEST = 5, FREE = -1 };

bool ipc_open(struct ipc *s, const char *runtime_dir, char *error, size_t size) {
    *s = (struct ipc){.address = {.sun_family = AF_UNIX}};
    for (int i = 0; i < IPC_CLIENTS; i++) s->client[i].fd = FREE;
    char *path = s->address.sun_path, lock[sizeof s->address.sun_path + 8];
    if (snprintf(path, sizeof s->address.sun_path, "%s/boardmarked.sock", runtime_dir) >= (int)sizeof s->address.sun_path) {
        snprintf(error, size, "XDG_RUNTIME_DIR is too long for a socket: %s", runtime_dir);
        return false;
    }
    snprintf(lock, sizeof lock, "%s.lock", path);
    int lock_until_the_process_ends = open(lock, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lock_until_the_process_ends < 0) {
        snprintf(error, size, "cannot open %s: %s", lock, strerror(errno));
        return false;
    }
    if (flock(lock_until_the_process_ends, LOCK_EX | LOCK_NB)) {
        snprintf(error, size, "boardmarkedd is already running; `pkill -x boardmarkedd` ends it");
        close(lock_until_the_process_ends);
        return false;
    }
    unlink(path);
    s->socket = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (bind(s->socket, (struct sockaddr *)&s->address, sizeof s->address) || listen(s->socket, 16)) {
        snprintf(error, size, "cannot listen on %s: %s", path, strerror(errno));
        return false;
    }
    return true;
}

void ipc_close(struct ipc *s) { unlink(s->address.sun_path); }

static void drop(struct client *c) {
    close(c->fd);
    free(c->last_status);
    *c = (struct client){.fd = FREE};
}

double ipc_poll(const struct ipc *s, struct pollfd fds[IPC_FDS]) {
    double wake = INFINITY;
    bool room = false;
    for (int i = 0; i < IPC_CLIENTS; i++) {
        const struct client *c = &s->client[i];
        room |= c->fd == FREE;
        fds[1 + i] = (struct pollfd){c->asked && !c->watching ? -1 : c->fd, POLLIN, 0};
        if (c->fd != FREE && !c->asked) wake = fmin(wake, c->connected_at + SECONDS_TO_SEND_A_REQUEST);
    }
    fds[0] = (struct pollfd){room ? s->socket : -1, POLLIN, 0};
    return wake;
}

struct client *ipc_read(struct ipc *s, struct pollfd *fds, double now) {
    for (int i = 0; i < IPC_CLIENTS; i++) {
        struct client *c = &s->client[i];
        if (c->fd == FREE && fds[0].revents) {
            int fd = accept4(s->socket, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
            if (fd >= 0) *c = (struct client){.fd = fd, .connected_at = now};
        }
        bool watcher_left = c->watching && fds[1 + i].revents;
        fds[1 + i].revents = 0;
        if (watcher_left) drop(c);
        if (c->fd == FREE || c->asked) continue;
        ssize_t n = recv(c->fd, c->request + c->length, sizeof c->request - 1 - c->length, 0);
        if (n < 0 && errno == EAGAIN) {
            if (now - c->connected_at >= SECONDS_TO_SEND_A_REQUEST) drop(c);
            continue;
        }
        if (n < 0 || (n == 0 && !c->length)) { drop(c); continue; }
        c->length += n;
        char *end = memchr(c->request, '\n', c->length);
        if (!end && n > 0 && c->length < sizeof c->request - 1) continue;
        c->request[end ? (size_t)(end - c->request) : c->length] = 0;
        c->asked = true;
        return c;
    }
    return NULL;
}

void ipc_answer(struct client *c, const char *text) {
    send(c->fd, text, strlen(text), MSG_NOSIGNAL);
    drop(c);
}

void ipc_tell(struct client *watcher, const char *line) {
    ssize_t size = strlen(line);
    bool stopped_reading = send(watcher->fd, line, size, MSG_NOSIGNAL) != size;
    if (stopped_reading) drop(watcher);
}
