#include "kde.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "org-kde-plasma-virtual-desktop-client-protocol.h"
#include "plasma-window-management-client-protocol.h"

enum {
    WINDOWS_VERSION = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION,
    DESKTOPS_VERSION = ORG_KDE_PLASMA_VIRTUAL_DESKTOP_OUTPUT_ENTERED_SINCE_VERSION,
    ID = 64,
    POINTS_PER_SIDE = 32,
    POINTS_LEFT_FOR_PANELS_AND_GAPS = POINTS_PER_SIDE * POINTS_PER_SIDE / 10,
};
static const uint32_t FILLS_THE_MONITOR = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZED | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN;
static const char EVERY_MONITOR[] = "";

struct name {
    struct name *next;
    char text[ID];
};

struct window {
    struct window *next;
    struct org_kde_plasma_window *proxy;
    struct area area;
    uint32_t state;
    struct name *desktops, *activities;
};

struct shown_desktop {
    struct shown_desktop *next;
    char monitor[64], desktop[ID];
};

struct virtual_desktop {
    char id[ID];
};

static struct org_kde_plasma_window_management *manager;
static struct org_kde_plasma_virtual_desktop_management *desktop_manager;
static struct window *windows;
static struct shown_desktop *shown_desktops;
static bool shows_only_the_desktop, changed;
static char current_activity[ID];

static void drop_name(struct name **names, const char *text) {
    while (*names && strcmp((*names)->text, text)) names = &(*names)->next;
    if (!*names) return;
    struct name *dropped = *names;
    *names = dropped->next;
    free(dropped);
}

static void add_name(struct name **names, const char *text) {
    drop_name(names, text);
    struct name *name = calloc(1, sizeof *name);
    snprintf(name->text, sizeof name->text, "%s", text);
    name->next = *names;
    *names = name;
}

static bool includes(const struct name *names, const char *text) {
    while (names && strcmp(names->text, text)) names = names->next;
    return names;
}

static void on_title(void *data, struct org_kde_plasma_window *proxy, const char *title) {}
static void on_app_id(void *data, struct org_kde_plasma_window *proxy, const char *id) {}
static void on_desktop_number(void *data, struct org_kde_plasma_window *proxy, int32_t number) {}
static void on_icon_name(void *data, struct org_kde_plasma_window *proxy, const char *name) {}
static void on_initial_state(void *data, struct org_kde_plasma_window *proxy) {}
static void on_parent(void *data, struct org_kde_plasma_window *proxy, struct org_kde_plasma_window *parent) {}
static void on_icon(void *data, struct org_kde_plasma_window *proxy) {}
static void on_pid(void *data, struct org_kde_plasma_window *proxy, uint32_t pid) {}
static void on_menu(void *data, struct org_kde_plasma_window *proxy, const char *service, const char *path) {}
static void on_resource_name(void *data, struct org_kde_plasma_window *proxy, const char *name) {}

static void on_state(void *data, struct org_kde_plasma_window *proxy, uint32_t state) {
    ((struct window *)data)->state = state;
    changed = true;
}

static void on_geometry(void *data, struct org_kde_plasma_window *proxy, int32_t x, int32_t y, uint32_t w, uint32_t h) {
    ((struct window *)data)->area = (struct area){x, y, w, h};
    changed = true;
}

static void on_desktop_left(void *data, struct org_kde_plasma_window *proxy, const char *desktop) {
    drop_name(&((struct window *)data)->desktops, desktop);
    changed = true;
}

static void on_desktop_entered(void *data, struct org_kde_plasma_window *proxy, const char *desktop) {
    add_name(&((struct window *)data)->desktops, desktop);
    changed = true;
}

static void on_activity_entered(void *data, struct org_kde_plasma_window *proxy, const char *activity) {
    add_name(&((struct window *)data)->activities, activity);
    changed = true;
}

static void on_activity_left(void *data, struct org_kde_plasma_window *proxy, const char *activity) {
    drop_name(&((struct window *)data)->activities, activity);
    changed = true;
}

static void on_unmapped(void *data, struct org_kde_plasma_window *proxy) {
    struct window *window = data, **at = &windows;
    while (*at != window) at = &(*at)->next;
    *at = window->next;
    while (window->desktops) drop_name(&window->desktops, window->desktops->text);
    while (window->activities) drop_name(&window->activities, window->activities->text);
    org_kde_plasma_window_destroy(proxy);
    free(window);
    changed = true;
}

static const struct org_kde_plasma_window_listener window_listener = {
    .title_changed = on_title, .app_id_changed = on_app_id, .state_changed = on_state, .virtual_desktop_changed = on_desktop_number,
    .themed_icon_name_changed = on_icon_name, .unmapped = on_unmapped, .initial_state = on_initial_state, .parent_window = on_parent,
    .geometry = on_geometry, .icon_changed = on_icon, .pid_changed = on_pid, .virtual_desktop_entered = on_desktop_entered,
    .virtual_desktop_left = on_desktop_left, .application_menu = on_menu, .activity_entered = on_activity_entered,
    .activity_left = on_activity_left, .resource_name_changed = on_resource_name};

static void on_show_desktop(void *data, struct org_kde_plasma_window_management *m, uint32_t state) {
    shows_only_the_desktop = state == ORG_KDE_PLASMA_WINDOW_MANAGEMENT_SHOW_DESKTOP_ENABLED;
    changed = true;
}

static void on_window(void *data, struct org_kde_plasma_window_management *m, uint32_t number, const char *id) {
    struct window *window = calloc(1, sizeof *window);
    window->proxy = org_kde_plasma_window_management_get_window_by_uuid(m, id);
    org_kde_plasma_window_add_listener(window->proxy, &window_listener, window);
    window->next = windows;
    windows = window;
}

static void on_window_without_id(void *data, struct org_kde_plasma_window_management *m, uint32_t number) {}
static void on_order(void *data, struct org_kde_plasma_window_management *m, struct wl_array *numbers) {}
static void on_order_of_ids(void *data, struct org_kde_plasma_window_management *m, const char *ids) {}
static void on_new_order(void *data, struct org_kde_plasma_window_management *m) {}
static const struct org_kde_plasma_window_management_listener manager_listener = {
    .show_desktop_changed = on_show_desktop, .window = on_window_without_id, .stacking_order_changed = on_order,
    .stacking_order_uuid_changed = on_order_of_ids, .window_with_uuid = on_window, .stacking_order_changed_2 = on_new_order};

static struct shown_desktop *shown_on(const char *monitor) {
    struct shown_desktop *s = shown_desktops;
    while (s && strcmp(s->monitor, monitor)) s = s->next;
    return s;
}

static void show_desktop_on(const char *monitor, const char *desktop) {
    struct shown_desktop *s = shown_on(monitor);
    if (!s) {
        s = calloc(1, sizeof *s);
        snprintf(s->monitor, sizeof s->monitor, "%s", monitor);
        s->next = shown_desktops;
        shown_desktops = s;
    }
    snprintf(s->desktop, sizeof s->desktop, "%s", desktop);
    changed = true;
}

static void on_id(void *data, struct org_kde_plasma_virtual_desktop *proxy, const char *id) {}
static void on_name(void *data, struct org_kde_plasma_virtual_desktop *proxy, const char *name) {}
static void on_activated(void *data, struct org_kde_plasma_virtual_desktop *proxy) { show_desktop_on(EVERY_MONITOR, ((struct virtual_desktop *)data)->id); }
static void on_deactivated(void *data, struct org_kde_plasma_virtual_desktop *proxy) {}
static void on_desktop_done(void *data, struct org_kde_plasma_virtual_desktop *proxy) {}
static void on_position(void *data, struct org_kde_plasma_virtual_desktop *proxy, uint32_t index) {}
static void on_output_entered(void *data, struct org_kde_plasma_virtual_desktop *proxy, const char *monitor) {
    show_desktop_on(monitor, ((struct virtual_desktop *)data)->id);
}
static void on_removed(void *data, struct org_kde_plasma_virtual_desktop *proxy) {
    org_kde_plasma_virtual_desktop_destroy(proxy);
    free(data);
}
static const struct org_kde_plasma_virtual_desktop_listener desktop_listener = {
    .desktop_id = on_id, .name = on_name, .activated = on_activated, .deactivated = on_deactivated, .done = on_desktop_done,
    .removed = on_removed, .position = on_position, .output_entered = on_output_entered};

static void on_desktop_created(void *data, struct org_kde_plasma_virtual_desktop_management *m, const char *id, uint32_t position) {
    struct virtual_desktop *desktop = calloc(1, sizeof *desktop);
    snprintf(desktop->id, sizeof desktop->id, "%s", id);
    org_kde_plasma_virtual_desktop_add_listener(org_kde_plasma_virtual_desktop_management_get_virtual_desktop(m, id), &desktop_listener, desktop);
}
static void on_desktop_removed(void *data, struct org_kde_plasma_virtual_desktop_management *m, const char *id) {}
static void on_desktops_done(void *data, struct org_kde_plasma_virtual_desktop_management *m) {}
static void on_rows(void *data, struct org_kde_plasma_virtual_desktop_management *m, uint32_t rows) {}
static const struct org_kde_plasma_virtual_desktop_management_listener desktop_manager_listener = {
    .desktop_created = on_desktop_created, .desktop_removed = on_desktop_removed, .done = on_desktops_done, .rows = on_rows};

void kde_on_global(struct wl_registry *registry, uint32_t id, const char *name, uint32_t version) {
    if (!strcmp(name, org_kde_plasma_window_management_interface.name) && version >= WINDOWS_VERSION) {
        manager = wl_registry_bind(registry, id, &org_kde_plasma_window_management_interface, WINDOWS_VERSION);
        org_kde_plasma_window_management_add_listener(manager, &manager_listener, NULL);
    }
    if (!strcmp(name, org_kde_plasma_virtual_desktop_management_interface.name)) {
        desktop_manager = wl_registry_bind(registry, id, &org_kde_plasma_virtual_desktop_management_interface, version < DESKTOPS_VERSION ? version : DESKTOPS_VERSION);
        org_kde_plasma_virtual_desktop_management_add_listener(desktop_manager, &desktop_manager_listener, NULL);
    }
}

bool kde_is_found(void) { return manager; }

bool kde_has_changed_since_the_last_question(void) {
    bool answer = changed;
    changed = false;
    return answer;
}

void kde_set_activity(const char *activity) {
    if (!strcmp(activity, current_activity)) return;
    snprintf(current_activity, sizeof current_activity, "%s", activity);
    changed = true;
}

static bool is_shown_on(const struct window *window, const char *desktop) {
    bool minimized = window->state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED;
    bool on_every_desktop = !window->desktops, in_every_activity = !window->activities;
    return !minimized && (on_every_desktop || includes(window->desktops, desktop)) && (in_every_activity || includes(window->activities, current_activity));
}

static bool contains(struct area a, double x, double y) { return x >= a.x && y >= a.y && x < a.x + a.w && y < a.y + a.h; }

enum cover kde_cover(const char *monitor, struct area area) {
    const struct shown_desktop *of_this_monitor = shown_on(monitor), *shown = of_this_monitor ? of_this_monitor : shown_on(EVERY_MONITOR);
    bool hidden[POINTS_PER_SIDE][POINTS_PER_SIDE] = {0};
    int points_in_sight = POINTS_PER_SIDE * POINTS_PER_SIDE;
    if (shows_only_the_desktop) return COVER_NONE;
    for (const struct window *w = windows; w; w = w->next) {
        if (!is_shown_on(w, shown ? shown->desktop : "")) continue;
        bool is_on_monitor = contains(area, w->area.x + w->area.w / 2, w->area.y + w->area.h / 2);
        if (is_on_monitor && w->state & FILLS_THE_MONITOR) return COVER_FULLSCREEN;
        for (int row = 0; row < POINTS_PER_SIDE; row++)
            for (int column = 0; column < POINTS_PER_SIDE; column++) {
                double x = area.x + area.w * (column + 0.5) / POINTS_PER_SIDE, y = area.y + area.h * (row + 0.5) / POINTS_PER_SIDE;
                if (hidden[row][column] || !contains(w->area, x, y)) continue;
                hidden[row][column] = true;
                points_in_sight--;
            }
    }
    return points_in_sight <= POINTS_LEFT_FOR_PANELS_AND_GAPS ? COVER_WINDOW : COVER_NONE;
}
