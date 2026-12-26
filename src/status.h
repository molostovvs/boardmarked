#pragma once
#include <stdbool.h>
#include <stdio.h>

char *status_of_monitors(const char *config_path, const char *config_error, bool with_gpu_ms);
void print_json_string(FILE *f, const char *text);
char *status_refusal(const char *problem, const char *what);
