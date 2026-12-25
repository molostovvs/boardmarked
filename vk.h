// Vulkan 1.3 device, output images, memory and submission. Knows nothing about what is drawn.
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>

struct wl_display;
struct wl_surface;

enum { MAX_OUTPUTS = 8 };

struct image {
    VkFormat format;
    uint32_t w, h, levels;
    VkImageUsageFlags usage;
    VkImage image;
    VkImageView view;
};

struct pipeline {
    const uint32_t *vert, *frag;   // SPIR-V
    size_t vert_size, frag_size;
    VkSpecializationInfo constants;   // of the fragment shader
    VkPrimitiveTopology topology;
    VkFormat format;
    VkPipelineLayout layout;
};

extern struct vk {
    VkDevice dev;
    VkQueue queue;
    uint32_t count;                // output images: a swapchain, or one offscreen image without a surface
    struct image out[MAX_OUTPUTS];
    int stale;                     // the swapchain no longer fits the surface, open the outputs again
} vk;

_Noreturn void die(const char *message);
#define VK(call) vk_check(call, #call)
void vk_check(VkResult result, const char *call);

void vk_open(struct wl_display *display, struct wl_surface *surface);   // both NULL: offscreen
void vk_open_outputs(uint32_t w, uint32_t h, VkImageUsageFlags usage);
void vk_close_outputs(void);       // the compositor keeps showing the last frame

VkBuffer vk_buffer(VkDeviceSize size, VkBufferUsageFlags usage);
// One block for all of them, because the NVIDIA driver rounds every block up to 2 MiB. The buffer may be NULL.
VkDeviceMemory vk_allocate(struct image *images, int n, VkBuffer buffer);
void vk_destroy_images(struct image *images, int n);
VkDeviceMemory vk_map(VkBuffer buffer, void **data);
VkPipeline vk_pipeline(const struct pipeline *p);

VkCommandBuffer vk_begin_once(void);
void vk_end_once(VkCommandBuffer c);     // submits, waits, and makes the copies visible
VkCommandBuffer vk_begin(uint32_t output);   // the commands that draw this output, recorded once
void vk_end(uint32_t output, VkImageLayout from);
void vk_label(VkCommandBuffer c, const char *name);   // starts a named group for debugging tools, NULL ends it
void vk_barrier(VkCommandBuffer c, VkImage image, VkImageLayout from, VkImageLayout to);
void vk_begin_rendering(VkCommandBuffer c, const struct image *target, VkImageLayout layout, VkAttachmentLoadOp load);

int vk_acquire(void);              // an output that the GPU and the compositor no longer use, or -1
void vk_submit(uint32_t output);
double vk_wait(uint32_t output);   // waits for an offscreen output, returns its GPU time in ms
void vk_read_output(VkCommandBuffer c, VkBuffer to);   // copies the drawn offscreen output
