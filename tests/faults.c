#define _GNU_SOURCE
#include <dlfcn.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

#define REAL(function) ((PFN_##function)dlsym(RTLD_NEXT, #function))

__attribute__((constructor)) static void keep_faults_out_of_child_processes(void) { unsetenv("LD_PRELOAD"); }

static const char *fault_file(const char *name) {
    static _Thread_local char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/fault-%s", getenv("XDG_RUNTIME_DIR"), name);
    return path;
}

static bool as_long_as_the_file_exists(const char *name) { return !access(fault_file(name), F_OK); }
static bool once(const char *name) { return !unlink(fault_file(name)); }

VkResult vkAllocateMemory(VkDevice device, const VkMemoryAllocateInfo *info, const VkAllocationCallbacks *callbacks, VkDeviceMemory *memory) {
    if (as_long_as_the_file_exists("no-memory-for-buffers")) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    return REAL(vkAllocateMemory)(device, info, callbacks, memory);
}

VkResult vkCreateSwapchainKHR(VkDevice device, const VkSwapchainCreateInfoKHR *info, const VkAllocationCallbacks *callbacks, VkSwapchainKHR *swapchain) {
    if (as_long_as_the_file_exists("no-memory-for-swapchain")) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    return REAL(vkCreateSwapchainKHR)(device, info, callbacks, swapchain);
}

VkResult vkAcquireNextImageKHR(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout, VkSemaphore semaphore, VkFence fence, uint32_t *image) {
    VkResult result = REAL(vkAcquireNextImageKHR)(device, swapchain, timeout, semaphore, fence, image);
    return result == VK_SUCCESS && once("suboptimal") ? VK_SUBOPTIMAL_KHR : result;
}

VkResult vkQueueSubmit2(VkQueue queue, uint32_t count, const VkSubmitInfo2 *submits, VkFence fence) {
    if (once("submit-fails")) return VK_ERROR_UNKNOWN;
    return REAL(vkQueueSubmit2)(queue, count, submits, fence);
}

static int overflow_the_stack(int depth) {
    enum { SMALLER_THAN_THE_GUARD_PAGE = 1024 };
    volatile char frame[SMALLER_THAN_THE_GUARD_PAGE];
    frame[0] = (char)depth;
    return depth < 0 ? 0 : overflow_the_stack(depth + 1) + frame[0];
}

VkResult vkCreateGraphicsPipelines(VkDevice device, VkPipelineCache cache, uint32_t count, const VkGraphicsPipelineCreateInfo *infos,
                                   const VkAllocationCallbacks *callbacks, VkPipeline *pipelines) {
    if (once("compiler-never-ends")) while (true) pause();
    if (once("compiler-overflows-the-stack")) overflow_the_stack(0);
    return REAL(vkCreateGraphicsPipelines)(device, cache, count, infos, callbacks, pipelines);
}
