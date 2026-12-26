#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { NO_BUS = -1 };

struct portal {
    int bus;
    bool prefers_light;
    bool logged_in;
    uint32_t last_serial, question, question_for_old_portals;
    size_t length;
    uint8_t received[4096];
};

void portal_open(struct portal *p);
void portal_read(struct portal *p);
void portal_close(struct portal *p);
