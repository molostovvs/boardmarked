#pragma once
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/un.h>

enum { IPC_CLIENTS = 16, IPC_FDS = 1 + IPC_CLIENTS };

struct ipc {
    int socket;
    struct sockaddr_un address;
    struct client {
        int fd;
        double connected_at;
        size_t length;
        char request[256];
        bool asked;
        double answer_at_the_latest;
        bool watching;
        char *last_status;
        double last_status_at, last_cost;
    } client[IPC_CLIENTS];
};

bool ipc_open(struct ipc *s, const char *runtime_dir, char *error, size_t size);
void ipc_close(struct ipc *s);

double ipc_poll(const struct ipc *s, struct pollfd fds[IPC_FDS]);
struct client *ipc_read(struct ipc *s, const struct pollfd *fds, double now);
void ipc_answer(struct client *c, const char *text);
void ipc_tell(struct client *watcher, const char *line);
