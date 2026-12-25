// Vulkan 1.3 device, output images, memory and submission. Knows nothing about what is drawn.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <vulkan/vulkan.h>

struct wl_display;
struct wl_surface;

enum { MAX_IMAGES = 8 };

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
    VkSpecializationInfo constants;   // of both shaders
    VkPrimitiveTopology topology;
    VkBlendFactor blend_new, blend_old;   // what the new color and the old one are multiplied with; both 0: no blending
    VkFormat format;
    VkPipelineLayout layout;
};

extern struct vk {
    dev_t preferred_device;               // of the compositor, 0: not known; set it before vk_open
    VkDevice dev;
    _Atomic uint64_t allocated;           // bytes that vk_allocate gave out since the start
} vk;

// What a scene draws to: the swapchain of one monitor, or one offscreen image.
struct output {
    VkSurfaceKHR surface;          // NULL: offscreen
    uint32_t count;
    struct image image[MAX_IMAGES];
    bool out_of_date;              // the swapchain cannot show frames any more, the last one is lost: open the output again
    bool suboptimal;               // it still shows them, a new one would do it better
    int variant;                   // 0 or 1: which of an image's two recordings vk_begin, vk_end and vk_submit use

    // private to vk.c
    VkSwapchainKHR swapchain;
    VkDeviceMemory memory;
    VkCommandBuffer cmd[2][MAX_IMAGES];
    VkFence done[MAX_IMAGES];      // the GPU finished the last submission of this image
    VkSemaphore acquired[MAX_IMAGES + 1], rendered[MAX_IMAGES];
    VkQueryPool stamps;            // GPU time at the start and the end of the last timed frame
    VkCommandBuffer clock[2];      // write them, before and after the commands of an image
    uint64_t frames;
};

_Noreturn void die(const char *message);
#define VK(call) vk_check(call, #call)
void vk_check(VkResult result, const char *call);
extern void (*vk_failed)(void);    // called before an error ends the program, unless memory was missing

void vk_open(struct wl_display *display);   // NULL: only offscreen outputs
VkSurfaceKHR vk_surface(struct wl_display *display, struct wl_surface *surface);
void vk_destroy_surface(VkSurfaceKHR surface);
bool vk_open_output(struct output *o, uint32_t w, uint32_t h);   // false: not enough memory for a swapchain
void vk_close_output(struct output *o);     // waits for the GPU; the compositor keeps showing the last frame

VkBuffer vk_buffer(VkDeviceSize size, VkBufferUsageFlags usage);
// One block for all of them, because the NVIDIA driver rounds every block up to 2 MiB. The buffer may be NULL.
VkDeviceMemory vk_allocate(struct image *images, int n, VkBuffer buffer);
bool vk_try_allocate(struct image *images, int n, VkBuffer buffer, VkDeviceMemory *memory);   // false: not enough memory
void vk_destroy_images(struct image *images, int n);
VkDeviceMemory vk_map(VkBuffer buffer, void **data);
VkPipeline vk_pipeline(const struct pipeline *p);   // NULL when the driver does not accept the shaders

VkCommandBuffer vk_begin_once(void);
void vk_end_once(VkCommandBuffer c);     // submits, waits, and makes the copies visible
VkCommandBuffer vk_begin(struct output *o, uint32_t image);   // the commands that draw this image, recorded once
void vk_end(struct output *o, uint32_t image);
void vk_label(VkCommandBuffer c, const char *name);   // starts a named group for debugging tools, NULL ends it
void vk_barrier(VkCommandBuffer c, VkImage image, VkImageLayout from, VkImageLayout to);
void vk_begin_rendering(VkCommandBuffer c, const struct image *target, VkAttachmentLoadOp load);   // clears to 0

int vk_acquire(struct output *o);  // an image that the GPU and the compositor no longer use, or -1
void vk_submit(struct output *o, uint32_t image);
double vk_wait(struct output *o, uint32_t image);          // waits for an offscreen image, returns its GPU time in ms
double vk_gpu_ms(struct output *o);                        // the GPU time of a recent frame, or -1; does not wait
void vk_read(struct output *o, VkCommandBuffer c, VkBuffer to);   // copies the drawn offscreen image
