#pragma once
#include <stdbool.h>

struct crash_handler_stack { _Alignas(16) char bytes[1 << 16]; };

void crash_open(const char *runtime_dir);
void crash_enter_thread(struct crash_handler_stack *stack);
void crash_leave_thread(void);
bool crash_blames(const char *scene);
void crash_forgive(void);
void crash_name_suspects(const char *scenes_in_lines);
void crash_blame_suspects(void);
