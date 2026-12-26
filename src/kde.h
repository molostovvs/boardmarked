#pragma once
#include "hyprland.h"
#include <stdint.h>
#include <wayland-client.h>

struct area { double x, y, w, h; };

void kde_on_global(struct wl_registry *registry, uint32_t id, const char *name, uint32_t version);
bool kde_is_found(void);
bool kde_has_changed_since_the_last_question(void);
void kde_set_activity(const char *activity);
enum cover kde_cover(const char *monitor, struct area area);
