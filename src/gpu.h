#pragma once
#include <stdint.h>
#include <sys/types.h>

struct wl_registry;

enum { DMABUF_VERSION_WITH_FEEDBACK = 4 };

extern dev_t gpu_of_compositor;

void gpu_ask_compositor(struct wl_registry *registry, uint32_t dmabuf_id);
