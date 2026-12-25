// Plain checks for the test programs. NDEBUG would remove assert.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(ok) ((ok) ? 0 : (failures++, fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok)))
#define CHECK_STR(got, want) check_string(__FILE__, __LINE__, got, want)

static inline void check_string(const char *file, int line, const char *got, const char *want) {
    if (!strcmp(got, want)) return;
    failures++;
    fprintf(stderr, "%s:%d: got  \"%s\"\n%*swant \"%s\"\n", file, line, got, (int)strlen(file) + 6, "", want);
}
