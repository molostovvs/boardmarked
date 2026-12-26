#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { NO_BUS = -1, ACTIVITY_ID = 64 };

struct session_bus {
    int socket;
    bool prefers_light;
    bool follows_activities;
    char activity[ACTIVITY_ID];
    bool logged_in;
    uint32_t last_serial, question_for_theme, question_for_old_portals, question_for_activity;
    size_t length;
    uint8_t received[4096];
};

void session_bus_open(struct session_bus *b);
void session_bus_follow_activities(struct session_bus *b);
void session_bus_read(struct session_bus *b);
void session_bus_close(struct session_bus *b);
