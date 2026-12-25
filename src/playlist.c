#include "playlist.h"
#include <stdlib.h>
#include <string.h>

static void shuffle(struct playlist *l) {
    for (int i = l->count - 1; i > 0; i--) {
        int k = arc4random_uniform(i + 1), t = l->order[i];
        l->order[i] = l->order[k];
        l->order[k] = t;
    }
}

static void shuffle_without_a_repetition(struct playlist *l) {
    int last = l->order[l->count - 1];
    do shuffle(l); while (*l->order == last);
}

const char *playlist_chosen(const struct playlist *l) { return l->scenes[l->order[l->at]]; }

bool playlist_choose(struct playlist *l, const char *scene) {
    for (int i = 0; i < l->count; i++)
        if (!strcmp(l->scenes[l->order[i]], scene)) {
            l->at = i;
            return true;
        }
    return false;
}

void playlist_move(struct playlist *l, int by) {
    if (!l->count) return;
    l->at += by;
    if (l->at < 0) l->at = l->count - 1;
    if (l->at < l->count) return;
    l->at = 0;
    if (l->shuffled && l->count > 1) shuffle_without_a_repetition(l);
}

static bool is_same(const struct playlist *a, const struct playlist *b) {
    if (a->count != b->count || a->shuffled != b->shuffled || !a->scenes || !b->scenes) return false;
    for (int i = 0; i < a->count; i++)
        if (strcmp(a->scenes[i], b->scenes[i])) return false;
    return true;
}

void playlist_replace(struct playlist *l, char **owned_scenes, bool shuffled, const char *scene_to_go_on_at) {
    struct playlist new = {.scenes = owned_scenes, .shuffled = shuffled};
    while (owned_scenes[new.count]) new.count++;
    if (is_same(&new, l)) { playlist_free(&new); return; }
    new.order = calloc(new.count + 1, sizeof *new.order);
    for (int i = 0; i < new.count; i++) new.order[i] = i;
    if (shuffled) shuffle(&new);
    playlist_choose(&new, scene_to_go_on_at);
    playlist_free(l);
    *l = new;
}

void playlist_free(struct playlist *l) {
    for (char **s = l->scenes; s && *s; s++) free(*s);
    free(l->scenes);
    free(l->order);
}
