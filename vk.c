#include "vk.h"
#define VK_USE_PLATFORM_WAYLAND_KHR
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan_wayland.h>

struct vk vk;

static VkInstance instance;
static VkPhysicalDevice gpu;
static uint32_t family;
static VkSurfaceKHR surface;
static VkSwapchainKHR swapchain;
static VkDeviceMemory offscreen;
static VkCommandPool pool;
static VkCommandBuffer cmd[MAX_OUTPUTS];
static VkFence done[MAX_OUTPUTS];               // the GPU finished the last submission of this output
static VkSemaphore acquired[MAX_OUTPUTS + 1], rendered[MAX_OUTPUTS];
static VkQueryPool stamps;
static float ns_per_stamp;
static PFN_vkCmdBeginDebugUtilsLabelEXT begin_label;
static PFN_vkCmdEndDebugUtilsLabelEXT end_label;

void vk_check(VkResult r, const char *call) {
    if (r == VK_SUCCESS) return;
    fprintf(stderr, "Vulkan error %d in %s\n", r, call);
    exit(1);
}

static int has_extension(VkPhysicalDevice d, const char *name) {
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(d, NULL, &n, NULL);
    VkExtensionProperties *e = malloc(n * sizeof *e);
    vkEnumerateDeviceExtensionProperties(d, NULL, &n, e);
    int found = 0;
    for (uint32_t i = 0; i < n; i++) found |= !strcmp(e[i].extensionName, name);
    free(e);
    return found;
}

// A queue family that draws and, with a surface, presents to it; -1 when this device cannot run the wallpaper.
static int usable_family(VkPhysicalDevice d) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.apiVersion < VK_API_VERSION_1_3 || !has_extension(d, VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME)
        || (surface && !has_extension(d, VK_KHR_SWAPCHAIN_EXTENSION_NAME))) return -1;
    VkQueueFamilyProperties q[16];
    uint32_t n = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(d, &n, q);
    for (uint32_t i = 0; i < n; i++) {
        VkBool32 ok = 1;
        if (surface) VK(vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &ok));
        if (ok && q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) return i;
    }
    return -1;
}

void vk_open(struct wl_display *display, struct wl_surface *wl) {
    // Overlays and frame generators install layers for games into every Vulkan process.
    setenv("VK_LOADER_LAYERS_DISABLE", "~implicit~", 0);
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "terrain-waves", .apiVersion = VK_API_VERSION_1_3};
    const char *ie[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME, VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
                                .enabledExtensionCount = wl ? 3 : 1, .ppEnabledExtensionNames = ie};
    VkResult r = vkCreateInstance(&ici, NULL, &instance);
    if (r == VK_ERROR_INCOMPATIBLE_DRIVER || r == VK_ERROR_EXTENSION_NOT_PRESENT) die("no Vulkan driver that can draw to Wayland");
    VK(r);
    if (wl) {
        VkWaylandSurfaceCreateInfoKHR si = {VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR, .display = display, .surface = wl};
        VK(vkCreateWaylandSurfaceKHR(instance, &si, NULL, &surface));
    }
    VkPhysicalDevice d[16];
    uint32_t n = 16;
    r = vkEnumeratePhysicalDevices(instance, &n, d);
    if (r != VK_INCOMPLETE) VK(r);
    int f = -1;
    for (uint32_t i = 0; i < n && f < 0; i++) f = usable_family(gpu = d[i]);
    if (f < 0) die("no device with Vulkan 1.3 and VK_KHR_dynamic_rendering_local_read that can draw to this display");
    family = f;
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(gpu, &p);
    ns_per_stamp = p.limits.timestampPeriod;

    float priority = 1;
    VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority};
    VkPhysicalDeviceDynamicRenderingLocalReadFeaturesKHR local = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_LOCAL_READ_FEATURES_KHR, NULL, 1};
    VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &local, .synchronization2 = 1, .dynamicRendering = 1};
    const char *de[] = {VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME, VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
                             .enabledExtensionCount = wl ? 2 : 1, .ppEnabledExtensionNames = de};
    VK(vkCreateDevice(gpu, &di, NULL, &vk.dev));
    vkGetDeviceQueue(vk.dev, family, 0, &vk.queue);

    uint32_t tools = 0;
    VK(vkGetPhysicalDeviceToolProperties(gpu, &tools, NULL));
    if (tools) {
        begin_label = (PFN_vkCmdBeginDebugUtilsLabelEXT)vkGetInstanceProcAddr(instance, "vkCmdBeginDebugUtilsLabelEXT");
        end_label = (PFN_vkCmdEndDebugUtilsLabelEXT)vkGetInstanceProcAddr(instance, "vkCmdEndDebugUtilsLabelEXT");
    }
    VkCommandPoolCreateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family};
    VK(vkCreateCommandPool(vk.dev, &ci, NULL, &pool));
    if (!wl) {
        VkQueryPoolCreateInfo qp = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2};
        VK(vkCreateQueryPool(vk.dev, &qp, NULL, &stamps));
    }
}

static uint32_t memory_type(uint32_t allowed, VkMemoryPropertyFlags wanted) {
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(gpu, &m);
    for (uint32_t i = 0; i < m.memoryTypeCount; i++)
        if (allowed >> i & 1 && (m.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
    die("no suitable Vulkan memory type");
}

VkBuffer vk_buffer(VkDeviceSize size, VkBufferUsageFlags usage) {
    VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
    VkBuffer b;
    VK(vkCreateBuffer(vk.dev, &ci, NULL, &b));
    return b;
}

static void create_view(struct image *im) {
    VkImageViewCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im->image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                .format = im->format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, im->levels, 0, 1}};
    VK(vkCreateImageView(vk.dev, &ci, NULL, &im->view));
}

VkDeviceMemory vk_allocate(struct image *images, int n, VkBuffer buffer) {
    VkDeviceSize offset[n + 1], end = 0;
    VkMemoryRequirements r;
    uint32_t types = ~0u;
    for (int i = 0; i <= n; i++) {
        if (i < n) {
            struct image *im = &images[i];
            VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = im->format,
                                    .extent = {im->w, im->h, 1}, .mipLevels = im->levels, .arrayLayers = 1, .samples = 1, .usage = im->usage};
            VK(vkCreateImage(vk.dev, &ci, NULL, &im->image));
            vkGetImageMemoryRequirements(vk.dev, im->image, &r);
        } else {
            if (!buffer) break;
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(gpu, &p);
            vkGetBufferMemoryRequirements(vk.dev, buffer, &r);
            if (r.alignment < p.limits.bufferImageGranularity) r.alignment = p.limits.bufferImageGranularity;
        }
        offset[i] = (end + r.alignment - 1) / r.alignment * r.alignment;
        end = offset[i] + r.size;
        types &= r.memoryTypeBits;
    }
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = end,
                               .memoryTypeIndex = memory_type(types, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VkDeviceMemory m;
    VK(vkAllocateMemory(vk.dev, &ai, NULL, &m));
    for (int i = 0; i < n; i++) {
        VK(vkBindImageMemory(vk.dev, images[i].image, m, offset[i]));
        create_view(&images[i]);
    }
    if (buffer) VK(vkBindBufferMemory(vk.dev, buffer, m, offset[n]));
    return m;
}

void vk_destroy_images(struct image *images, int n) {
    for (int i = 0; i < n; i++) {
        vkDestroyImageView(vk.dev, images[i].view, NULL);
        vkDestroyImage(vk.dev, images[i].image, NULL);
    }
}

VkDeviceMemory vk_map(VkBuffer buffer, void **data) {
    VkMemoryRequirements r;
    vkGetBufferMemoryRequirements(vk.dev, buffer, &r);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = r.size,
        .memoryTypeIndex = memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    VkDeviceMemory m;
    VK(vkAllocateMemory(vk.dev, &ai, NULL, &m));
    VK(vkBindBufferMemory(vk.dev, buffer, m, 0));
    VK(vkMapMemory(vk.dev, m, 0, VK_WHOLE_SIZE, 0, data));
    return m;
}

static void open_swapchain(uint32_t w, uint32_t h, VkImageUsageFlags usage) {
    VkSurfaceCapabilitiesKHR caps;
    VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps));
    if ((caps.supportedUsageFlags & usage) != usage) die("the display does not support the image usage the wallpaper needs");
    VkSwapchainCreateInfoKHR ci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = surface, .minImageCount = caps.minImageCount,
        .imageFormat = VK_FORMAT_B8G8R8A8_UNORM, .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, .imageExtent = {w, h},
        .imageArrayLayers = 1, .imageUsage = usage, .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = 1};
    VK(vkCreateSwapchainKHR(vk.dev, &ci, NULL, &swapchain));
    VkImage images[MAX_OUTPUTS];
    vk.count = MAX_OUTPUTS;
    VK(vkGetSwapchainImagesKHR(vk.dev, swapchain, &vk.count, images));
    for (uint32_t i = 0; i < vk.count; i++) {
        vk.out[i] = (struct image){VK_FORMAT_B8G8R8A8_UNORM, w, h, 1, usage, images[i], NULL};
        create_view(&vk.out[i]);
    }
}

void vk_open_outputs(uint32_t w, uint32_t h, VkImageUsageFlags usage) {
    vk.stale = 0;
    if (surface) open_swapchain(w, h, usage);
    else {
        vk.count = 1;
        vk.out[0] = (struct image){VK_FORMAT_B8G8R8A8_UNORM, w, h, 1, usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, NULL, NULL};
        offscreen = vk_allocate(vk.out, 1, NULL);
    }
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = vk.count};
    VK(vkAllocateCommandBuffers(vk.dev, &ai, cmd));
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
    VkSemaphoreCreateInfo si = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (uint32_t i = 0; i < vk.count; i++) VK(vkCreateFence(vk.dev, &fi, NULL, &done[i]));
    for (uint32_t i = 0; surface && i < vk.count; i++) VK(vkCreateSemaphore(vk.dev, &si, NULL, &rendered[i]));
    for (uint32_t i = 0; surface && i <= vk.count; i++) VK(vkCreateSemaphore(vk.dev, &si, NULL, &acquired[i]));
}

void vk_close_outputs(void) {
    VK(vkDeviceWaitIdle(vk.dev));
    if (surface) {
        for (uint32_t i = 0; i < vk.count; i++) vkDestroyImageView(vk.dev, vk.out[i].view, NULL);
        vkDestroySwapchainKHR(vk.dev, swapchain, NULL);
    } else {
        vk_destroy_images(vk.out, 1);
        vkFreeMemory(vk.dev, offscreen, NULL);
    }
    vkFreeCommandBuffers(vk.dev, pool, vk.count, cmd);
    for (uint32_t i = 0; i < vk.count; i++) vkDestroyFence(vk.dev, done[i], NULL);
    for (uint32_t i = 0; surface && i < vk.count; i++) vkDestroySemaphore(vk.dev, rendered[i], NULL);
    for (uint32_t i = 0; surface && i <= vk.count; i++) vkDestroySemaphore(vk.dev, acquired[i], NULL);
    vk.count = 0;
}

static VkShaderModule shader(const uint32_t *code, size_t size) {
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
    VkShaderModule m;
    VK(vkCreateShaderModule(vk.dev, &ci, NULL, &m));
    return m;
}

VkPipeline vk_pipeline(const struct pipeline *p) {
    VkPipelineShaderStageCreateInfo stages[] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = shader(p->vert, p->vert_size), .pName = "main"},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = shader(p->frag, p->frag_size), .pName = "main",
         .pSpecializationInfo = &p->constants}};
    VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = p->topology,
                                                 .primitiveRestartEnable = p->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineColorBlendAttachmentState write = {.colorWriteMask = 15};
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &write};
    VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dynamic};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &p->format};
    VkGraphicsPipelineCreateInfo ci = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs,
        .pMultisampleState = &ms, .pColorBlendState = &cb, .pDynamicState = &ds, .layout = p->layout};
    VkPipeline pipeline;
    VK(vkCreateGraphicsPipelines(vk.dev, NULL, 1, &ci, NULL, &pipeline));
    vkDestroyShaderModule(vk.dev, stages[0].module, NULL);
    vkDestroyShaderModule(vk.dev, stages[1].module, NULL);
    return pipeline;
}

VkCommandBuffer vk_begin_once(void) {
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = 1};
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    VkCommandBuffer c;
    VK(vkAllocateCommandBuffers(vk.dev, &ai, &c));
    VK(vkBeginCommandBuffer(c, &bi));
    return c;
}

void vk_end_once(VkCommandBuffer c) {
    VkMemoryBarrier2 b = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, NULL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_HOST_READ_BIT};
    VkDependencyInfo d = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &b};
    vkCmdPipelineBarrier2(c, &d);
    VK(vkEndCommandBuffer(c));
    VkCommandBufferSubmitInfo ci = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = c};
    VkSubmitInfo2 si = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2, .commandBufferInfoCount = 1, .pCommandBufferInfos = &ci};
    VK(vkQueueSubmit2(vk.queue, 1, &si, NULL));
    VK(vkQueueWaitIdle(vk.queue));
    vkFreeCommandBuffers(vk.dev, pool, 1, &c);
}

VkCommandBuffer vk_begin(uint32_t i) {
    VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VK(vkBeginCommandBuffer(cmd[i], &bi));
    if (stamps) {
        vkCmdResetQueryPool(cmd[i], stamps, 0, 2);
        vkCmdWriteTimestamp2(cmd[i], VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, stamps, 0);
    }
    return cmd[i];
}

void vk_end(uint32_t i, VkImageLayout from) {
    vk_barrier(cmd[i], vk.out[i].image, from, surface ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    if (stamps) vkCmdWriteTimestamp2(cmd[i], VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, stamps, 1);
    VK(vkEndCommandBuffer(cmd[i]));
}

void vk_label(VkCommandBuffer c, const char *name) {
    VkDebugUtilsLabelEXT l = {VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT, .pLabelName = name};
    if (!begin_label) return;
    if (name) begin_label(c, &l); else end_label(c);
}

void vk_barrier(VkCommandBuffer c, VkImage image, VkImageLayout from, VkImageLayout to) {
    const VkPipelineStageFlags2 color = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                shaders = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    VkPipelineStageFlags2 stage[2] = {0};
    VkAccessFlags2 access[2] = {0};
    for (int i = 0; i < 2; i++)
        switch (i ? to : from) {
        // The old content is gone, but the previous frame may still read it, and a swapchain image arrives at this stage.
        case VK_IMAGE_LAYOUT_UNDEFINED: stage[i] = color | shaders; break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            stage[i] = color; access[i] = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT; break;
        case VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR:
            stage[i] = color | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            access[i] = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_INPUT_ATTACHMENT_READ_BIT; break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: stage[i] = shaders; access[i] = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT; break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: stage[i] = VK_PIPELINE_STAGE_2_COPY_BIT; access[i] = VK_ACCESS_2_TRANSFER_WRITE_BIT; break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: stage[i] = VK_PIPELINE_STAGE_2_COPY_BIT; access[i] = VK_ACCESS_2_TRANSFER_READ_BIT; break;
        default: break;             // the present semaphore covers VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
        }
    VkImageMemoryBarrier2 b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, NULL, stage[0], access[0], stage[1], access[1], from, to,
                               VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image,
                               {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1}};
    VkDependencyInfo d = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &b};
    vkCmdPipelineBarrier2(c, &d);
}

void vk_begin_rendering(VkCommandBuffer c, const struct image *target, VkImageLayout layout, VkAttachmentLoadOp load) {
    VkRenderingAttachmentInfo a = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = target->view,
                                   .imageLayout = layout, .loadOp = load, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    VkRect2D area = {{0, 0}, {target->w, target->h}};
    VkViewport vp = {0, 0, target->w, target->h, 0, 1};
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &a};
    vkCmdBeginRendering(c, &ri);
    vkCmdSetViewport(c, 0, 1, &vp);
    vkCmdSetScissor(c, 0, 1, &area);
}

int vk_acquire(void) {
    uint32_t i = 0;
    if (surface) {
        VkSemaphore free = acquired[vk.count];
        VkResult r = vkAcquireNextImageKHR(vk.dev, swapchain, 0, free, NULL, &i);
        if (r == VK_NOT_READY || r == VK_TIMEOUT) return -1;
        if (r == VK_ERROR_OUT_OF_DATE_KHR) { vk.stale = 1; return -1; }
        if (r == VK_SUBOPTIMAL_KHR) vk.stale = 1; else VK(r);
        // The fence below proves that the submission that waited on the output's old semaphore is over.
        acquired[vk.count] = acquired[i];
        acquired[i] = free;
    }
    VK(vkWaitForFences(vk.dev, 1, &done[i], 1, UINT64_MAX));
    return i;
}

void vk_submit(uint32_t i) {
    VK(vkResetFences(vk.dev, 1, &done[i]));
    VkSemaphoreSubmitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = acquired[i], .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT};
    VkSemaphoreSubmitInfo signal = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = rendered[i], .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
    VkCommandBufferSubmitInfo ci = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = cmd[i]};
    uint32_t semaphores = surface ? 1 : 0;
    VkSubmitInfo2 si = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2, .waitSemaphoreInfoCount = semaphores, .pWaitSemaphoreInfos = &wait,
                        .commandBufferInfoCount = 1, .pCommandBufferInfos = &ci, .signalSemaphoreInfoCount = semaphores, .pSignalSemaphoreInfos = &signal};
    VK(vkQueueSubmit2(vk.queue, 1, &si, done[i]));
    if (!surface) return;
    VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &rendered[i],
                           .swapchainCount = 1, .pSwapchains = &swapchain, .pImageIndices = &i};
    VkResult r = vkQueuePresentKHR(vk.queue, &pi);
    if (r == VK_SUBOPTIMAL_KHR || r == VK_ERROR_OUT_OF_DATE_KHR) vk.stale = 1; else VK(r);
}

double vk_wait(uint32_t i) {
    uint64_t t[2];
    VK(vkWaitForFences(vk.dev, 1, &done[i], 1, UINT64_MAX));
    VK(vkGetQueryPoolResults(vk.dev, stamps, 0, 2, sizeof t, t, sizeof *t, VK_QUERY_RESULT_64_BIT));
    return (t[1] - t[0]) * ns_per_stamp * 1e-6;
}

void vk_read_output(VkCommandBuffer c, VkBuffer to) {
    VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {vk.out[0].w, vk.out[0].h, 1}};
    vkCmdCopyImageToBuffer(c, vk.out[0].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, 1, &copy);
}
