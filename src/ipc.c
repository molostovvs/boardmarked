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

static const double PATIENCE = 5;       // seconds that a client has to send its request

bool ipc_open(struct ipc *s, const char *runtime_dir, char *error, size_t size) {
    *s = (struct ipc){.address = {.sun_family = AF_UNIX}};
    for (int i = 0; i < IPC_CLIENTS; i++) s->client[i].fd = -1;
    char *path = s->address.sun_path, lock[sizeof s->address.sun_path + 8];
    if (snprintf(path, sizeof s->address.sun_path, "%s/boardmarked.sock", runtime_dir) >= (int)sizeof s->address.sun_path) {
        snprintf(error, size, "XDG_RUNTIME_DIR is too long for a socket: %s", runtime_dir);
        return false;
    }
    // The kernel drops this lock with the process, so whoever holds it may replace the socket of a crashed daemon.
    snprintf(lock, sizeof lock, "%s.lock", path);
    int fd = open(lock, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0) {
        snprintf(error, size, "cannot open %s: %s", lock, strerror(errno));
        return false;
    }
    if (flock(fd, LOCK_EX | LOCK_NB)) {
        snprintf(error, size, "boardmarkedd is already running; `pkill -x boardmarkedd` ends it");
        close(fd);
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
    *c = (struct client){.fd = -1};
}

double ipc_poll(const struct ipc *s, struct pollfd *fds) {
    double wake = INFINITY;
    bool room = false;
    for (int i = 0; i < IPC_CLIENTS; i++) {
        const struct client *c = &s->client[i];
        room |= c->fd < 0;
        fds[1 + i] = (struct pollfd){c->asked && !c->watching ? -1 : c->fd, POLLIN, 0};
        if (c->fd >= 0 && !c->asked) wake = fmin(wake, c->since + PATIENCE);
    }
    fds[0] = (struct pollfd){room ? s->socket : -1, POLLIN, 0};
    return wake;
}

struct client *ipc_read(struct ipc *s, const struct pollfd *fds, double now) {
    for (int i = 0; i < IPC_CLIENTS; i++) {
        struct client *c = &s->client[i];
        if (c->fd < 0 && fds[0].revents) {
            int fd = accept4(s->socket, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
            if (fd >= 0) *c = (struct client){.fd = fd, .since = now};
        }
        bool watcher_left = c->watching && fds[1 + i].revents;
        if (watcher_left) drop(c);
        if (c->fd < 0 || c->asked) continue;
        ssize_t n = recv(c->fd, c->request + c->length, sizeof c->request - 1 - c->length, 0);
        if (n < 0 && errno == EAGAIN) {
            if (now - c->since >= PATIENCE) drop(c);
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
    // An answer is much smaller than the buffer of a socket, so it never waits for the client.
    send(c->fd, text, strlen(text), MSG_NOSIGNAL);
    drop(c);
}

void ipc_tell(struct client *watcher, const char *line) {
    ssize_t size = strlen(line);
    bool stopped_reading = send(watcher->fd, line, size, MSG_NOSIGNAL) != size;
    if (stopped_reading) drop(watcher);
}
