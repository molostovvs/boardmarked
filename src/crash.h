// After a crash, systemd starts the daemon again, and the scene that broke the graphics driver would break it again.
// So the daemon leaves the names of the scenes on screen in a file when it crashes, and does not open them after that.
#pragma once
#include <stdbool.h>

void crash_open(const char *runtime_dir);
bool crash_blames(const char *scene);
void crash_forgive(void);
void crash_suspects(const char *scenes);     // one per line: who to blame when the daemon crashes from now on
void crash_save(void);                       // safe in a signal handler
