#pragma once
#include <stdbool.h>
#include <sys/types.h>

struct hypr {
    char dir[108];
    int events;
};

enum cover { COVER_UNKNOWN = -1, COVER_NONE, COVER_WINDOW, COVER_FULLSCREEN };

bool hypr_find(struct hypr *h, const char *runtime_dir, pid_t compositor);
static inline bool hypr_is_found(const struct hypr *h) { return *h->dir; }
bool hypr_connect(struct hypr *h);
static inline bool hypr_is_connected(const struct hypr *h) { return h->events >= 0; }
void hypr_disconnect(struct hypr *h);
bool hypr_read(struct hypr *h);
char *hypr_ask(const struct hypr *h);
enum cover hypr_cover(const char *answer, const char *monitor, bool settings_open);
