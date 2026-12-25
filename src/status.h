#pragma once
#include <stdbool.h>

char *status_of_monitors(const char *config_path, const char *config_error, bool with_gpu_ms);
char *status_refusal(const char *problem, const char *what);
