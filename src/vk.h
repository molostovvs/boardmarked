#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <vulkan/vulkan.h>

struct wl_display;
struct wl_surface;

enum { MAX_IMAGES = 8, RECORDINGS_OF_AN_IMAGE = 2 };
enum { NO_IMAGE = -1, GPU_TIME_UNKNOWN = -1 };
typedef bool enough_memory;

struct image {
    VkFormat format;
    uint32_t w, h, levels;
    VkImageUsageFlags usage;
    VkImage image;
    VkImageView view;
};

struct pipeline {
    const uint32_t *vert, *frag;
    size_t vert_size, frag_size;
    VkSpecializationInfo constants;
    VkPrimitiveTopology topology;
    VkCullModeFlags cull;
    VkFrontFace front;
    VkBlendFactor blend_new, blend_old;
    VkFormat format;
    VkPipelineLayout layout;
};

extern struct vk {
    dev_t preferred_device;
    VkDevice dev;
    _Atomic uint64_t bytes_allocated_since_start;
} vk;

struct output {
    VkSurfaceKHR surface;
    uint32_t count;
    struct image image[MAX_IMAGES];
    bool out_of_date, suboptimal;
    int variant;

    VkSwapchainKHR swapchain;
    VkDeviceMemory memory;
    VkCommandBuffer recording[RECORDINGS_OF_AN_IMAGE][MAX_IMAGES];
    VkFence gpu_is_done[MAX_IMAGES];
    VkSemaphore acquired[MAX_IMAGES + 1], rendered[MAX_IMAGES];
    VkQueryPool start_and_end;
    VkCommandBuffer write_start, write_end;
    uint64_t frames;
};

static inline bool is_on_a_monitor(const struct output *o) { return o->surface; }

_Noreturn void die(const char *message);
#define VK(call) vk_check(call, #call)
void vk_check(VkResult result, const char *call);
extern void (*vk_before_the_driver_ends_the_program)(void);

void vk_open(struct wl_display *display_or_null_for_offscreen);
VkSurfaceKHR vk_surface(struct wl_display *display, struct wl_surface *surface);
void vk_destroy_surface(VkSurfaceKHR surface);
enough_memory vk_open_output(struct output *o, uint32_t w, uint32_t h);
void vk_close_output(struct output *o);

VkBuffer vk_buffer(VkDeviceSize size, VkBufferUsageFlags usage);
VkDeviceMemory vk_allocate(struct image *images, int n, VkBuffer buffer_or_null);
enough_memory vk_try_allocate(struct image *images, int n, VkBuffer buffer_or_null, VkDeviceMemory *memory);
void vk_destroy_images(struct image *images, int n);
VkDeviceMemory vk_map(VkBuffer buffer, void **data);
VkPipeline vk_pipeline(const struct pipeline *p);

VkCommandBuffer vk_begin_once(void);
void vk_end_once(VkCommandBuffer c);
VkCommandBuffer vk_begin(struct output *o, uint32_t image);
void vk_end(struct output *o, uint32_t image);
void vk_label(VkCommandBuffer c, const char *name_or_null_to_end);
void vk_barrier(VkCommandBuffer c, VkImage image, VkImageLayout from, VkImageLayout to);
void vk_begin_rendering(VkCommandBuffer c, const struct image *target, VkAttachmentLoadOp load);

int vk_acquire(struct output *o);
void vk_submit(struct output *o, uint32_t image);
double vk_wait_for_gpu_ms(struct output *offscreen, uint32_t image);
double vk_gpu_ms(struct output *o);
void vk_read(struct output *offscreen, VkCommandBuffer c, VkBuffer to);
