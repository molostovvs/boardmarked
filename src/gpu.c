#include "gpu.h"
#include <string.h>
#include <unistd.h>
#include "linux-dmabuf-unstable-v1-client-protocol.h"

dev_t gpu_of_compositor;

static void on_main_device(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback, struct wl_array *device) {
    if (device->size == sizeof gpu_of_compositor) memcpy(&gpu_of_compositor, device->data, sizeof gpu_of_compositor);
}

static void on_format_table(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback, int32_t fd, uint32_t size) { close(fd); }
static void on_done(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback) { zwp_linux_dmabuf_feedback_v1_destroy(feedback); }
static void on_tranche_done(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback) {}
static void on_tranche_target(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback, struct wl_array *device) {}
static void on_tranche_formats(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback, struct wl_array *indices) {}
static void on_tranche_flags(void *data, struct zwp_linux_dmabuf_feedback_v1 *feedback, uint32_t flags) {}

static const struct zwp_linux_dmabuf_feedback_v1_listener feedback_listener = {
    on_done, on_format_table, on_main_device, on_tranche_done, on_tranche_target, on_tranche_formats, on_tranche_flags};

void gpu_ask_compositor(struct wl_registry *registry, uint32_t dmabuf_id) {
    struct zwp_linux_dmabuf_v1 *dmabuf = wl_registry_bind(registry, dmabuf_id, &zwp_linux_dmabuf_v1_interface, DMABUF_VERSION_WITH_FEEDBACK);
    zwp_linux_dmabuf_feedback_v1_add_listener(zwp_linux_dmabuf_v1_get_default_feedback(dmabuf), &feedback_listener, NULL);
    zwp_linux_dmabuf_v1_destroy(dmabuf);
}
