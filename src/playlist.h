#pragma once
#include <stdbool.h>

struct playlist {
    char **scenes;
    int *order, count, at;
    bool shuffled;
};

const char *playlist_chosen(const struct playlist *l);
bool playlist_choose(struct playlist *l, const char *scene);
void playlist_move(struct playlist *l, int by);
void playlist_replace(struct playlist *l, char **owned_scenes, bool shuffled, const char *scene_to_go_on_at);
void playlist_free(struct playlist *l);
