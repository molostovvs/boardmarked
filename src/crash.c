#include "crash.h"
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { SECOND_SIGNAL_ENDS_THE_PROCESS = SA_RESETHAND };

static char path[PATH_MAX], blamed[8192], suspects[8192];

void crash_blame_suspects(void) {
    int fd = *suspects || *blamed ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600) : -1;
    if (fd < 0) return;
    if (write(fd, blamed, strlen(blamed)) >= 0 && write(fd, suspects, strlen(suspects)) >= 0) close(fd);
}

static void on_crash(int signal) {
    crash_blame_suspects();
    raise(signal);
}

void crash_enter_thread(struct crash_handler_stack *stack) { sigaltstack(&(stack_t){.ss_sp = stack->bytes, .ss_size = sizeof stack->bytes}, NULL); }
void crash_leave_thread(void) { sigaltstack(&(stack_t){.ss_flags = SS_DISABLE}, NULL); }

void crash_open(const char *runtime_dir) {
    static struct crash_handler_stack stack_of_the_first_thread;
    crash_enter_thread(&stack_of_the_first_thread);
    snprintf(path, sizeof path, "%s/boardmarked.crash", runtime_dir);
    FILE *f = fopen(path, "r");
    if (f) {
        blamed[fread(blamed, 1, sizeof blamed - 1, f)] = 0;
        fclose(f);
    }
    static const int signals[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE};
    struct sigaction a = {.sa_handler = on_crash, .sa_flags = SECOND_SIGNAL_ENDS_THE_PROCESS | SA_ONSTACK};
    for (size_t i = 0; i < sizeof signals / sizeof *signals; i++) sigaction(signals[i], &a, NULL);
}

bool crash_blames(const char *scene) {
    size_t n = strlen(scene);
    for (const char *line = blamed; *line; line += strcspn(line, "\n"), line += *line == '\n')
        if (!strncmp(line, scene, n) && line[n] == '\n') return true;
    return false;
}

void crash_forgive(void) {
    if (*blamed) unlink(path);
    *blamed = 0;
}

void crash_name_suspects(const char *scenes_in_lines) { snprintf(suspects, sizeof suspects, "%s", scenes_in_lines); }
