#include "crash.h"
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char path[PATH_MAX], blamed[8192], suspects[8192];

void crash_save(void) {
    int fd = *suspects || *blamed ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600) : -1;
    if (fd < 0) return;
    if (write(fd, blamed, strlen(blamed)) >= 0 && write(fd, suspects, strlen(suspects)) >= 0) close(fd);
}

static void on_crash(int signal) {
    crash_save();
    raise(signal);                   // SA_RESETHAND: this time it ends the process
}

void crash_open(const char *runtime_dir) {
    snprintf(path, sizeof path, "%s/boardmarked.crash", runtime_dir);
    FILE *f = fopen(path, "r");
    if (f) {
        blamed[fread(blamed, 1, sizeof blamed - 1, f)] = 0;
        fclose(f);
    }
    static const int signals[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE};
    struct sigaction a = {.sa_handler = on_crash, .sa_flags = SA_RESETHAND};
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

void crash_suspects(const char *scenes) { snprintf(suspects, sizeof suspects, "%s", scenes); }
