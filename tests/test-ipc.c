// The socket of docs/ipc.md below the requests: lines, lazy clients, and only one daemon.
#include "check.h"
#include "ipc.h"
#include <errno.h>
#include <math.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static struct ipc ipc;
static char dir[] = "/tmp/boardmarked-XXXXXX", error[1024];
static double now = 100;             // the clock of the daemon

static int dial(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    CHECK(!connect(fd, (struct sockaddr *)&ipc.address, sizeof ipc.address));
    return fd;
}

static void say(int fd, const char *text) { CHECK(send(fd, text, strlen(text), MSG_NOSIGNAL) == (ssize_t)strlen(text)); }

// What the loop of the daemon does with the socket once. Never waits.
static struct client *turn(void) {
    struct pollfd fds[IPC_FDS];
    ipc_poll(&ipc, fds);
    poll(fds, IPC_FDS, 0);
    return ipc_read(&ipc, fds, now);
}

static double wake(void) {
    struct pollfd fds[IPC_FDS];
    return ipc_poll(&ipc, fds);
}

// The answer until the daemon closes the connection.
static const char *hear(int fd) {
    static char text[256];
    size_t length = 0;
    ssize_t n;
    while ((n = recv(fd, text + length, sizeof text - 1 - length, MSG_DONTWAIT)) > 0) length += n;
    text[length] = 0;
    if (n < 0 && errno == EAGAIN) strcpy(text, "still open");
    close(fd);
    return text;
}

static void requests(void) {
    CHECK(wake() == INFINITY && !turn());
    int fd = dial();
    say(fd, "status\n");
    struct client *c = turn();
    CHECK(c && c->asked);
    if (!c) return;
    CHECK_STR(c->request, "status");
    say(fd, "again\n");
    now += 10;                                     // an open request does not come again and does not time out
    CHECK(!turn() && wake() == INFINITY);
    ipc_answer(c, "{}\n");
    CHECK_STR(hear(fd), "{}\n");

    fd = dial();                                   // a line in two parts
    say(fd, "next ");
    CHECK(!turn());
    say(fd, "DP-1\nrest");
    c = turn();
    CHECK(c != NULL);
    if (c) CHECK_STR(c->request, "next DP-1");
    if (c) ipc_answer(c, "1");
    CHECK_STR(hear(fd), "1");

    fd = dial();                                   // without a line end, but the client has finished
    say(fd, "quit");
    CHECK(!turn());
    shutdown(fd, SHUT_WR);
    c = turn();
    CHECK(c != NULL);
    if (c) CHECK_STR(c->request, "quit");
    if (c) ipc_answer(c, "2");
    CHECK_STR(hear(fd), "2");

    fd = dial();                                   // an endless line
    char junk[1000];
    memset(junk, 'x', sizeof junk - 1);
    junk[sizeof junk - 1] = 0;
    say(fd, junk);
    c = turn();
    CHECK(c && strlen(c->request) == sizeof c->request - 1);
    if (c) ipc_answer(c, "3");
    close(fd);
}

static void lazy_clients(void) {
    int silent[IPC_CLIENTS], fd;
    for (int i = 0; i < IPC_CLIENTS; i++) silent[i] = dial();
    CHECK(!turn());
    CHECK(wake() == now + 5);
    fd = dial();                                   // no room for it now, so it waits
    say(fd, "status\n");
    CHECK(!turn());
    now += 5;
    turn();                                        // the silent ones are out
    struct client *c = turn();
    CHECK(c != NULL);
    if (c) ipc_answer(c, "4");
    CHECK_STR(hear(fd), "4");
    for (int i = 0; i < IPC_CLIENTS; i++) CHECK_STR(hear(silent[i]), "");
    CHECK(wake() == INFINITY);

    fd = dial();                                   // gone before the answer
    say(fd, "status\n");
    c = turn();
    close(fd);
    CHECK(c != NULL);
    if (c) ipc_answer(c, "5");
    fd = dial();                                   // gone before the question
    close(fd);
    CHECK(!turn() && wake() == INFINITY);
}

static void a_watcher_stays_without_wakeups_until_it_leaves(void) {
    int fd = dial();
    say(fd, "watch\n");
    struct client *c = turn();
    CHECK(c != NULL);
    if (!c) return;
    c->watching = true;
    char text[16] = "";
    for (int i = 0; i < 2; i++) {
        ipc_tell(c, "{}\n");
        CHECK(recv(fd, text, sizeof text, MSG_DONTWAIT) == 3);
        now += 10;
        CHECK(!turn() && wake() == INFINITY);
    }
    close(fd);
    CHECK(!turn() && c->fd < 0);
}

static void a_watcher_that_does_not_read_is_dropped(void) {
    int fd = dial();
    say(fd, "watch\n");
    struct client *c = turn();
    CHECK(c != NULL);
    if (!c) return;
    c->watching = true;
    for (int i = 0; i < 1000000 && c->fd >= 0; i++) ipc_tell(c, "{}\n");
    CHECK(c->fd < 0);
    close(fd);
}

static void one_daemon(void) {
    struct ipc second;
    CHECK(!ipc_open(&second, dir, error, sizeof error));
    CHECK_STR(error, "boardmarkedd is already running; `pkill -x boardmarkedd` ends it");
    int fd = dial();                               // the first one still has its socket
    close(fd);
    CHECK(!turn());
    ipc_close(&ipc);

    // A daemon that crashed leaves its files, but the kernel drops its lock.
    char crashed[] = "/tmp/boardmarked-XXXXXX";
    CHECK(mkdtemp(crashed) != NULL);
    if (!fork()) _exit(!ipc_open(&second, crashed, error, sizeof error));
    int status;
    CHECK(wait(&status) > 0 && status == 0);
    CHECK(!access(strcat(strcpy(error, crashed), "/boardmarked.sock"), F_OK));
    CHECK(ipc_open(&ipc, crashed, error, sizeof error));
    fd = dial();
    say(fd, "status\n");
    CHECK(turn() != NULL);
    close(fd);
    ipc_close(&ipc);
    snprintf(error, sizeof error, "rm -r '%s' '%s'", dir, crashed);
    CHECK(!system(error));
}

int main(void) {
    CHECK(mkdtemp(dir) != NULL);
    CHECK(ipc_open(&ipc, dir, error, sizeof error));
    requests();
    lazy_clients();
    a_watcher_stays_without_wakeups_until_it_leaves();
    a_watcher_that_does_not_read_is_dropped();
    one_daemon();
    return failures != 0;
}
