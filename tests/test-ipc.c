#include "check.h"
#include "ipc.h"
#include <errno.h>
#include <math.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static struct ipc ipc;
static char dir[] = "/tmp/boardmarked-XXXXXX", error[1024];
static double daemon_clock = 100;

static int dial(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    CHECK(!connect(fd, (struct sockaddr *)&ipc.address, sizeof ipc.address));
    return fd;
}

static void say(int fd, const char *text) { CHECK(send(fd, text, strlen(text), MSG_NOSIGNAL) == (ssize_t)strlen(text)); }

static struct client *turn_of_the_daemon_loop(void) {
    struct pollfd fds[IPC_FDS];
    ipc_poll(&ipc, fds);
    poll(fds, IPC_FDS, 0);
    return ipc_read(&ipc, fds, daemon_clock);
}

static double wake(void) {
    struct pollfd fds[IPC_FDS];
    return ipc_poll(&ipc, fds);
}

static const char *everything_until_the_end(int fd) {
    static char text[256];
    size_t length = 0;
    ssize_t n;
    while ((n = recv(fd, text + length, sizeof text - 1 - length, MSG_DONTWAIT)) > 0) length += n;
    text[length] = 0;
    if (n < 0 && errno == EAGAIN) strcpy(text, "still open");
    close(fd);
    return text;
}

static void open_request_comes_once_and_does_not_time_out(void) {
    CHECK(wake() == INFINITY && !turn_of_the_daemon_loop());
    int fd = dial();
    say(fd, "status\n");
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c && c->asked);
    if (!c) return;
    CHECK_STR(c->request, "status");
    say(fd, "again\n");
    daemon_clock += 10;
    CHECK(!turn_of_the_daemon_loop() && wake() == INFINITY);
    ipc_answer(c, "{}\n");
    CHECK_STR(everything_until_the_end(fd), "{}\n");
}

static void line_in_two_parts(void) {
    int fd = dial();
    say(fd, "next ");
    CHECK(!turn_of_the_daemon_loop());
    say(fd, "DP-1\nrest");
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c != NULL);
    if (c) CHECK_STR(c->request, "next DP-1");
    if (c) ipc_answer(c, "1");
    CHECK_STR(everything_until_the_end(fd), "1");
}

static void end_of_the_client_is_the_end_of_the_line(void) {
    int fd = dial();
    say(fd, "quit");
    CHECK(!turn_of_the_daemon_loop());
    shutdown(fd, SHUT_WR);
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c != NULL);
    if (c) CHECK_STR(c->request, "quit");
    if (c) ipc_answer(c, "2");
    CHECK_STR(everything_until_the_end(fd), "2");
}

static void endless_line_is_cut(void) {
    int fd = dial();
    char junk[1000];
    memset(junk, 'x', sizeof junk - 1);
    junk[sizeof junk - 1] = 0;
    say(fd, junk);
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c && strlen(c->request) == sizeof c->request - 1);
    if (c) ipc_answer(c, "3");
    close(fd);
}

static void silent_clients_make_room_after_5_seconds(void) {
    int silent[IPC_CLIENTS];
    for (int i = 0; i < IPC_CLIENTS; i++) silent[i] = dial();
    CHECK(!turn_of_the_daemon_loop());
    CHECK(wake() == daemon_clock + 5);
    int one_too_many = dial();
    say(one_too_many, "status\n");
    CHECK(!turn_of_the_daemon_loop());
    daemon_clock += 5;
    CHECK(!turn_of_the_daemon_loop());
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c != NULL);
    if (c) ipc_answer(c, "4");
    CHECK_STR(everything_until_the_end(one_too_many), "4");
    for (int i = 0; i < IPC_CLIENTS; i++) CHECK_STR(everything_until_the_end(silent[i]), "");
    CHECK(wake() == INFINITY);
}

static void clients_that_leave_early_do_no_harm(void) {
    int leaves_before_the_answer = dial();
    say(leaves_before_the_answer, "status\n");
    struct client *c = turn_of_the_daemon_loop();
    close(leaves_before_the_answer);
    CHECK(c != NULL);
    if (c) ipc_answer(c, "5");
    int leaves_before_the_question = dial();
    close(leaves_before_the_question);
    CHECK(!turn_of_the_daemon_loop() && wake() == INFINITY);
}

static void a_watcher_stays_without_wakeups_until_it_leaves(void) {
    int fd = dial();
    say(fd, "watch\n");
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c != NULL);
    if (!c) return;
    c->watching = true;
    char text[16] = "";
    for (int i = 0; i < 2; i++) {
        ipc_tell(c, "{}\n");
        CHECK(recv(fd, text, sizeof text, MSG_DONTWAIT) == 3);
        daemon_clock += 10;
        CHECK(!turn_of_the_daemon_loop() && wake() == INFINITY);
    }
    close(fd);
    CHECK(!turn_of_the_daemon_loop() && c->fd < 0);
}

static void a_watcher_that_asks_some_time_after_it_connected_stays(void) {
    int fd = dial();
    CHECK(!turn_of_the_daemon_loop());
    say(fd, "watch\n");
    struct pollfd fds[IPC_FDS];
    ipc_poll(&ipc, fds);
    poll(fds, IPC_FDS, 0);
    struct client *c = ipc_read(&ipc, fds, daemon_clock);
    CHECK(c != NULL);
    if (!c) return;
    c->watching = true;
    CHECK(!ipc_read(&ipc, fds, daemon_clock) && c->watching);
    close(fd);
    CHECK(!turn_of_the_daemon_loop());
}

static void a_watcher_that_does_not_read_is_dropped(void) {
    int fd = dial();
    say(fd, "watch\n");
    struct client *c = turn_of_the_daemon_loop();
    CHECK(c != NULL);
    if (!c) return;
    c->watching = true;
    for (int i = 0; i < 1000000 && c->fd >= 0; i++) ipc_tell(c, "{}\n");
    CHECK(c->fd < 0);
    close(fd);
}

static void second_daemon_is_refused_and_the_first_keeps_its_socket(void) {
    struct ipc second;
    CHECK(!ipc_open(&second, dir, error, sizeof error));
    CHECK_STR(error, "boardmarkedd is already running; `pkill -x boardmarkedd` ends it");
    close(dial());
    CHECK(!turn_of_the_daemon_loop());
    ipc_close(&ipc);
}

static void files_of_a_crashed_daemon_do_not_stop_the_next_one(void) {
    struct ipc second;
    char crashed[] = "/tmp/boardmarked-XXXXXX";
    CHECK(mkdtemp(crashed) != NULL);
    if (!fork()) _exit(!ipc_open(&second, crashed, error, sizeof error));
    int status;
    CHECK(wait(&status) > 0 && status == 0);
    CHECK(!access(strcat(strcpy(error, crashed), "/boardmarked.sock"), F_OK));
    CHECK(ipc_open(&ipc, crashed, error, sizeof error));
    int fd = dial();
    say(fd, "status\n");
    CHECK(turn_of_the_daemon_loop() != NULL);
    close(fd);
    ipc_close(&ipc);
    snprintf(error, sizeof error, "rm -r '%s' '%s'", dir, crashed);
    CHECK(!system(error));
}

int main(void) {
    CHECK(mkdtemp(dir) != NULL);
    CHECK(ipc_open(&ipc, dir, error, sizeof error));
    open_request_comes_once_and_does_not_time_out();
    line_in_two_parts();
    end_of_the_client_is_the_end_of_the_line();
    endless_line_is_cut();
    silent_clients_make_room_after_5_seconds();
    clients_that_leave_early_do_no_harm();
    a_watcher_stays_without_wakeups_until_it_leaves();
    a_watcher_that_asks_some_time_after_it_connected_stays();
    a_watcher_that_does_not_read_is_dropped();
    second_daemon_is_refused_and_the_first_keeps_its_socket();
    files_of_a_crashed_daemon_do_not_stop_the_next_one();
    return failures != 0;
}
