// The socket of the daemon (docs/ipc.md). Nothing here waits for a client.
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
        int fd;                      // -1: free
        double since;
        size_t length;
        char request[256];
        bool asked;                  // the request is complete and waits for ipc_answer
        double patience;             // for the daemon: when to answer at the latest
        bool watching;               // stays connected, for ipc_tell
        char *told;                  // for the daemon: what this client knows
        double told_at, cost;
    } client[IPC_CLIENTS];
};

// Makes sure that no other daemon runs, and listens. On an error returns false and fills `error`.
bool ipc_open(struct ipc *s, const char *runtime_dir, char *error, size_t size);
void ipc_close(struct ipc *s);

// Fills IPC_FDS entries for poll, and returns when ipc_read has to run even without an event.
double ipc_poll(const struct ipc *s, struct pollfd *fds);
// Takes new clients and bytes. Returns a client whose request is complete, or NULL; call it until it returns NULL.
struct client *ipc_read(struct ipc *s, const struct pollfd *fds, double now);
void ipc_answer(struct client *c, const char *text);
// Sends a line to a watching client, which stays connected.
void ipc_tell(struct client *c, const char *text);
