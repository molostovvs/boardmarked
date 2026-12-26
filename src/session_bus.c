#define _GNU_SOURCE
#include "session_bus.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

enum { PREFERS_LIGHT = 2, FIXED_HEADER = 16, MOST_TO_SEND = 512 };
enum message_type { CALL = 1, ANSWER, FAILURE, SIGNAL };
enum { NO_ANSWER_EXPECTED = 1, ONLY_WHEN_IT_RUNS = 2, PROTOCOL_VERSION = 1 };
enum field { PATH = 1, INTERFACE = 2, MEMBER = 3, ANSWER_TO = 5, DESTINATION = 6, SIGNATURE = 8 };
static const char OWN_BYTE_ORDER = __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? 'l' : 'B';

#define PORTAL "org.freedesktop.portal.Desktop"
#define SETTINGS "org.freedesktop.portal.Settings"
#define NAMESPACE "org.freedesktop.appearance"
#define KEY "color-scheme"
#define ACTIVITY_MANAGER "org.kde.ActivityManager"
#define ACTIVITIES "org.kde.ActivityManager.Activities"

struct method { const char *destination, *path, *interface, *member; };
static const struct method hello = {"org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "Hello"};
static const struct method add_match = {"org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "AddMatch"};
static const struct method read_one = {PORTAL, "/org/freedesktop/portal/desktop", SETTINGS, "ReadOne"};
static const struct method read_in_old_portals = {PORTAL, "/org/freedesktop/portal/desktop", SETTINGS, "Read"};
static const struct method current_activity = {ACTIVITY_MANAGER, "/ActivityManager/Activities", ACTIVITIES, "CurrentActivity"};
static const char preference_changes[] = "type='signal',sender='" PORTAL "',interface='" SETTINGS "',member='SettingChanged',arg0='" NAMESPACE "',arg1='" KEY "'";
static const char portal_starts[] = "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" PORTAL "'";
static const char activity_changes[] = "type='signal',sender='" ACTIVITY_MANAGER "',interface='" ACTIVITIES "',member='CurrentActivityChanged'";
static const char activity_manager_starts[] = "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" ACTIVITY_MANAGER "'";

static size_t aligned(size_t n, size_t to) { return (n + to - 1) / to * to; }

struct writer { _Alignas(8) uint8_t data[MOST_TO_SEND]; size_t length; };

static void align(struct writer *w, size_t to) { w->length = aligned(w->length, to); }
static void put_byte(struct writer *w, uint8_t value) { w->data[w->length++] = value; }

static void put_number(struct writer *w, uint32_t value) {
    align(w, sizeof value);
    memcpy(w->data + w->length, &value, sizeof value);
    w->length += sizeof value;
}

static void put_string(struct writer *w, const char *text) {
    put_number(w, strlen(text));
    strcpy((char *)w->data + w->length, text);
    w->length += strlen(text) + 1;
}

static void put_signature(struct writer *w, const char *text) {
    put_byte(w, strlen(text));
    strcpy((char *)w->data + w->length, text);
    w->length += strlen(text) + 1;
}

static void put_field(struct writer *w, enum field field, const char *type, const char *text) {
    align(w, 8);
    put_byte(w, field);
    put_signature(w, type);
    if (*type == 'g') put_signature(w, text); else put_string(w, text);
}

static uint32_t call(struct session_bus *b, const struct method *m, int flags, const char *signature, const char *first, const char *second) {
    struct writer w = {0};
    put_byte(&w, OWN_BYTE_ORDER);
    put_byte(&w, CALL);
    put_byte(&w, flags);
    put_byte(&w, PROTOCOL_VERSION);
    w.length = FIXED_HEADER;
    put_field(&w, PATH, "o", m->path);
    put_field(&w, INTERFACE, "s", m->interface);
    put_field(&w, MEMBER, "s", m->member);
    put_field(&w, DESTINATION, "s", m->destination);
    if (*signature) put_field(&w, SIGNATURE, "g", signature);
    uint32_t fields = w.length - FIXED_HEADER;
    align(&w, 8);
    size_t body = w.length;
    if (first) put_string(&w, first);
    if (second) put_string(&w, second);
    uint32_t sizes_and_serial[] = {w.length - body, ++b->last_serial, fields};
    memcpy(w.data + 4, sizes_and_serial, sizeof sizes_and_serial);
    send(b->socket, w.data, w.length, MSG_NOSIGNAL);
    return b->last_serial;
}

static void ask_for_theme(struct session_bus *b) { b->question_for_theme = call(b, &read_one, 0, "ss", NAMESPACE, KEY); }
static void ask_for_activity(struct session_bus *b) { b->question_for_activity = call(b, &current_activity, ONLY_WHEN_IT_RUNS, "", NULL, NULL); }

static void listen_to_activities(struct session_bus *b) {
    call(b, &add_match, NO_ANSWER_EXPECTED, "s", activity_changes, NULL);
    call(b, &add_match, NO_ANSWER_EXPECTED, "s", activity_manager_starts, NULL);
    ask_for_activity(b);
}

static socklen_t find_bus(struct sockaddr_un *a) {
    static const char path[] = "unix:path=", abstract[] = "unix:abstract=";
    const char *address = getenv("DBUS_SESSION_BUS_ADDRESS"), *runtime_dir = getenv("XDG_RUNTIME_DIR");
    bool is_path = address && !strncmp(address, path, strlen(path)), is_abstract = address && !strncmp(address, abstract, strlen(abstract));
    a->sun_family = AF_UNIX;
    int n;
    if (is_path || is_abstract) {
        address += strlen(is_path ? path : abstract);
        n = snprintf(a->sun_path, sizeof a->sun_path, "%s%.*s", is_abstract ? "@" : "", (int)strcspn(address, ",;"), address);
    } else n = snprintf(a->sun_path, sizeof a->sun_path, "%s/bus", runtime_dir ? runtime_dir : "");
    if (n >= (int)sizeof a->sun_path) return 0;
    if (is_abstract) *a->sun_path = 0;
    return offsetof(struct sockaddr_un, sun_path) + n + !is_abstract;
}

static void log_in(struct session_bus *b) {
    char user[16], text[64] = "", *end = text + 1;
    snprintf(user, sizeof user, "%u", getuid());
    end = stpcpy(end, "AUTH EXTERNAL ");
    for (const char *c = user; *c; c++) end += sprintf(end, "%02x", *c);
    end = stpcpy(end, "\r\nBEGIN\r\n");
    send(b->socket, text, end - text, MSG_NOSIGNAL);
}

void session_bus_open(struct session_bus *b) {
    struct sockaddr_un address = {0};
    socklen_t size = find_bus(&address);
    struct session_bus before = *b;
    *b = (struct session_bus){.socket = NO_BUS, .prefers_light = before.prefers_light, .follows_activities = before.follows_activities};
    int bus = size ? socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0) : NO_BUS;
    if (bus == NO_BUS) return;
    if (connect(bus, (struct sockaddr *)&address, size)) {
        close(bus);
        return;
    }
    b->socket = bus;
    log_in(b);
    call(b, &hello, NO_ANSWER_EXPECTED, "", NULL, NULL);
    call(b, &add_match, NO_ANSWER_EXPECTED, "s", preference_changes, NULL);
    call(b, &add_match, NO_ANSWER_EXPECTED, "s", portal_starts, NULL);
    ask_for_theme(b);
    if (b->follows_activities) listen_to_activities(b);
}

void session_bus_follow_activities(struct session_bus *b) {
    b->follows_activities = true;
    if (b->socket == NO_BUS) session_bus_open(b); else listen_to_activities(b);
}

void session_bus_close(struct session_bus *b) {
    if (b->socket != NO_BUS) close(b->socket);
    b->socket = NO_BUS;
}

struct reader { const uint8_t *data; size_t at, end; };
static const _Alignas(8) uint8_t nothing[8];

static const void *take(struct reader *r, size_t bytes, size_t alignment) {
    size_t from = aligned(r->at, alignment);
    bool is_there = from <= r->end && bytes <= r->end - from;
    r->at = is_there ? from + bytes : r->end;
    return is_there ? r->data + from : nothing;
}

static uint8_t get_byte(struct reader *r) { return *(const uint8_t *)take(r, 1, 1); }

static uint32_t get_number(struct reader *r) {
    uint32_t value;
    memcpy(&value, take(r, sizeof value, sizeof value), sizeof value);
    return value;
}

static const char *get_text(struct reader *r, size_t length) {
    const void *there = take(r, length + 1, 1);
    const char *text = there;
    return there != nothing && !text[length] ? text : "";
}

static const char *get_string(struct reader *r) { return get_text(r, get_number(r)); }
static const char *get_signature(struct reader *r) { return get_text(r, get_byte(r)); }

static bool get_preference(struct reader *r) {
    const char *type;
    do type = get_signature(r); while (!strcmp(type, "v"));
    return !strcmp(type, "u") && get_number(r) == PREFERS_LIGHT;
}

static void remember_activity(struct session_bus *b, struct reader *r) { snprintf(b->activity, sizeof b->activity, "%s", get_string(r)); }

static void handle(struct session_bus *b, enum message_type type, struct reader fields, struct reader body) {
    const char *member = "";
    uint32_t answer_to = 0;
    while (aligned(fields.at, 8) < fields.end) {
        take(&fields, 0, 8);
        enum field field = get_byte(&fields);
        char value_type = *get_signature(&fields);
        if (value_type == 'u') {
            uint32_t number = get_number(&fields);
            if (field == ANSWER_TO) answer_to = number;
        } else if (value_type == 'g') get_signature(&fields);
        else {
            const char *text = get_string(&fields);
            if (field == MEMBER) member = text;
        }
    }
    bool answers = answer_to && (answer_to == b->question_for_theme || answer_to == b->question_for_old_portals);
    if (type == ANSWER && answers) b->prefers_light = get_preference(&body);
    if (type == FAILURE && answer_to == b->question_for_theme) b->question_for_old_portals = call(b, &read_in_old_portals, 0, "ss", NAMESPACE, KEY);
    if (type == ANSWER && answer_to && answer_to == b->question_for_activity) remember_activity(b, &body);
    if (type != SIGNAL) return;
    if (!strcmp(member, "SettingChanged")) {
        get_string(&body);
        get_string(&body);
        b->prefers_light = get_preference(&body);
    }
    if (!strcmp(member, "CurrentActivityChanged")) remember_activity(b, &body);
    if (!strcmp(member, "NameOwnerChanged")) {
        bool is_the_portal = !strcmp(get_string(&body), PORTAL);
        get_string(&body);
        const char *new_owner = get_string(&body);
        if (*new_owner && is_the_portal) ask_for_theme(b);
        if (*new_owner && !is_the_portal) ask_for_activity(b);
    }
}

static size_t length_of_greeting(const struct session_bus *b) {
    const uint8_t *end = memmem(b->received, b->length, "\r\n", 2);
    return end ? end + 2 - b->received : 0;
}

static size_t length_of_message(const struct session_bus *b) {
    if (b->length < FIXED_HEADER) return 0;
    uint32_t sizes_and_serial[3];
    memcpy(sizes_and_serial, b->received + 4, sizeof sizes_and_serial);
    return aligned(FIXED_HEADER + (size_t)sizes_and_serial[2], 8) + sizes_and_serial[0];
}

static bool take_received(struct session_bus *b) {
    size_t length = b->logged_in ? length_of_message(b) : length_of_greeting(b);
    if (!length || length > b->length) return false;
    if (b->logged_in) {
        uint32_t fields;
        memcpy(&fields, b->received + 12, sizeof fields);
        size_t end_of_fields = FIXED_HEADER + (size_t)fields;
        handle(b, b->received[1], (struct reader){b->received, FIXED_HEADER, end_of_fields}, (struct reader){b->received, aligned(end_of_fields, 8), length});
    }
    b->logged_in = true;
    b->length -= length;
    memmove(b->received, b->received + length, b->length);
    return true;
}

void session_bus_read(struct session_bus *b) {
    for (;;) {
        ssize_t n = recv(b->socket, b->received + b->length, sizeof b->received - b->length, 0);
        if (n < 0 && errno == EAGAIN) return;
        bool bus_is_gone_or_sends_too_much = n <= 0;
        if (bus_is_gone_or_sends_too_much) {
            session_bus_close(b);
            return;
        }
        b->length += n;
        while (take_received(b)) {}
    }
}
