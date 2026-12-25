// Asks Hyprland what covers each monitor. It sends frame callbacks to a fully covered layer too, so they do not tell.
#pragma once
#include <stdbool.h>
#include <sys/types.h>

struct hypr {
    char dir[108];                   // empty: the compositor is not Hyprland
    int events;                      // the event socket, -1 without a connection
};

enum cover { COVER_UNKNOWN = -1, COVER_NONE, COVER_WINDOW, COVER_FULLSCREEN };

// Finds the sockets of the Hyprland with this pid. HYPRLAND_INSTANCE_SIGNATURE is not enough: tmux keeps the value of a
// dead session.
bool hypr_find(struct hypr *h, const char *runtime_dir, pid_t compositor);
bool hypr_connect(struct hypr *h);
// Reads the waiting events. Returns whether one of them can change what is covered. Closes a lost connection.
bool hypr_read(struct hypr *h);
// The answer with the state of all monitors, for hypr_cover. NULL when Hyprland does not answer. The caller frees it.
char *hypr_ask(const struct hypr *h);
// With `settings`, the window of boardmarked does not count while it is alone on its workspace.
enum cover hypr_cover(const char *answer, const char *monitor, bool settings);
