#include "vk.h"
#define VK_USE_PLATFORM_WAYLAND_KHR
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysmacros.h>
#include <vulkan/vulkan_wayland.h>

enum { FRAMES_BETWEEN_TIMED_ONES = 64 };

struct vk vk;
void (*vk_before_the_driver_ends_the_program)(void);

static VkInstance instance;
static VkPhysicalDevice gpu;
static uint32_t family;
static VkQueue queue;
static VkCommandPool pool;
static float ns_per_tick;
static PFN_vkCmdBeginDebugUtilsLabelEXT begin_label;
static PFN_vkCmdEndDebugUtilsLabelEXT end_label;

static bool is_missing_memory(VkResult r) { return r == VK_ERROR_OUT_OF_DEVICE_MEMORY || r == VK_ERROR_OUT_OF_HOST_MEMORY; }

void vk_check(VkResult r, const char *call) {
    if (r == VK_SUCCESS) return;
    if (!is_missing_memory(r) && vk_before_the_driver_ends_the_program) vk_before_the_driver_ends_the_program();
    char message[512];
    snprintf(message, sizeof message, "Vulkan error %d in %s", r, call);
    die(message);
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

enum { NOT_USABLE = -1, ANY_DEVICE, INTEGRATED_DEVICE, DEVICE_OF_THE_COMPOSITOR };

static int family_that_draws_to(VkPhysicalDevice d, struct wl_display *display) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.apiVersion < VK_API_VERSION_1_3 || (display && !has_extension(d, VK_KHR_SWAPCHAIN_EXTENSION_NAME))) return NOT_USABLE;
    VkQueueFamilyProperties q[16];
    uint32_t n = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(d, &n, q);
    for (uint32_t i = 0; i < n; i++) {
        if ((!display || vkGetPhysicalDeviceWaylandPresentationSupportKHR(d, i, display)) && q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) return i;
    }
    return NOT_USABLE;
}

static int suitability(VkPhysicalDevice d, struct wl_display *display) {
    if (family_that_draws_to(d, display) == NOT_USABLE) return NOT_USABLE;
    if (!display) return ANY_DEVICE;
    VkPhysicalDeviceDrmPropertiesEXT nodes = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                     has_extension(d, VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME) ? &nodes : NULL};
    vkGetPhysicalDeviceProperties2(d, &p);
    if (nodes.hasPrimary && makedev(nodes.primaryMajor, nodes.primaryMinor) == vk.preferred_device) return DEVICE_OF_THE_COMPOSITOR;
    if (nodes.hasRender && makedev(nodes.renderMajor, nodes.renderMinor) == vk.preferred_device) return DEVICE_OF_THE_COMPOSITOR;
    return p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? INTEGRATED_DEVICE : ANY_DEVICE;
}

static void disable_layers_for_games(void) { setenv("VK_LOADER_LAYERS_DISABLE", "~implicit~", 0); }

void vk_open(struct wl_display *display) {
    disable_layers_for_games();
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "boardmarked", .apiVersion = VK_API_VERSION_1_3};
    const char *ie[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME, VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
                                .enabledExtensionCount = display ? 3 : 1, .ppEnabledExtensionNames = ie};
    if (vkCreateInstance(&ici, NULL, &instance) != VK_SUCCESS)
        die("no Vulkan driver that can draw to Wayland. Install the one for your graphics card: vulkan-radeon, vulkan-intel or "
            "nvidia-utils on Arch, mesa-vulkan-drivers on Fedora, Debian and Ubuntu");
    VkPhysicalDevice d[16];
    uint32_t n = 16;
    bool driver_found_no_device = vkEnumeratePhysicalDevices(instance, &n, d) < 0;
    if (driver_found_no_device) n = 0;
    int best = NOT_USABLE;
    for (uint32_t i = 0; i < n; i++) {
        int s = suitability(d[i], display);
        if (s <= best) continue;
        best = s;
        gpu = d[i];
    }
    if (best == NOT_USABLE) die("no device with Vulkan 1.3 that can draw to this display");
    family = family_that_draws_to(gpu, display);
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(gpu, &p);
    ns_per_tick = p.limits.timestampPeriod;

    float priority = 1;
    VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority};
    VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .shaderDemoteToHelperInvocation = 1,
                                           .synchronization2 = 1, .dynamicRendering = 1};
    const char *de[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkPhysicalDeviceFeatures has, wanted = {0};
    vkGetPhysicalDeviceFeatures(gpu, &has);
    wanted.largePoints = has.largePoints;
    VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
                             .enabledExtensionCount = display ? 1 : 0, .ppEnabledExtensionNames = de, .pEnabledFeatures = &wanted};
    VK(vkCreateDevice(gpu, &di, NULL, &vk.dev));
    vkGetDeviceQueue(vk.dev, family, 0, &queue);

    uint32_t tools = 0;
    VK(vkGetPhysicalDeviceToolProperties(gpu, &tools, NULL));
    if (tools) {
        begin_label = (PFN_vkCmdBeginDebugUtilsLabelEXT)vkGetInstanceProcAddr(instance, "vkCmdBeginDebugUtilsLabelEXT");
        end_label = (PFN_vkCmdEndDebugUtilsLabelEXT)vkGetInstanceProcAddr(instance, "vkCmdEndDebugUtilsLabelEXT");
    }
    VkCommandPoolCreateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family};
    VK(vkCreateCommandPool(vk.dev, &ci, NULL, &pool));
}

VkSurfaceKHR vk_surface(struct wl_display *display, struct wl_surface *surface) {
    VkWaylandSurfaceCreateInfoKHR ci = {VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR, .display = display, .surface = surface};
    VkSurfaceKHR s;
    VK(vkCreateWaylandSurfaceKHR(instance, &ci, NULL, &s));
    VkBool32 ok;
    VK(vkGetPhysicalDeviceSurfaceSupportKHR(gpu, family, s, &ok));
    if (!ok) die("the Vulkan device cannot draw to this surface");
    return s;
}

void vk_destroy_surface(VkSurfaceKHR surface) { vkDestroySurfaceKHR(instance, surface, NULL); }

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

enough_memory vk_try_allocate(struct image *images, int n, VkBuffer buffer, VkDeviceMemory *memory) {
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
    VkResult result = vkAllocateMemory(vk.dev, &ai, NULL, memory);
    if (is_missing_memory(result)) {
        *memory = NULL;
        for (int i = 0; i < n; i++) vkDestroyImage(vk.dev, images[i].image, NULL);
        return false;
    }
    vk_check(result, "vkAllocateMemory");
    vk.bytes_allocated_since_start += ai.allocationSize;
    for (int i = 0; i < n; i++) {
        VK(vkBindImageMemory(vk.dev, images[i].image, *memory, offset[i]));
        create_view(&images[i]);
    }
    if (buffer) VK(vkBindBufferMemory(vk.dev, buffer, *memory, offset[n]));
    return true;
}

VkDeviceMemory vk_allocate(struct image *images, int n, VkBuffer buffer) {
    VkDeviceMemory memory;
    if (!vk_try_allocate(images, n, buffer, &memory)) die("not enough GPU memory");
    return memory;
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

static enough_memory open_swapchain(struct output *o, uint32_t w, uint32_t h) {
    VkSurfaceCapabilitiesKHR caps;
    VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, o->surface, &caps));
    VkSwapchainCreateInfoKHR ci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = o->surface, .minImageCount = caps.minImageCount,
        .imageFormat = VK_FORMAT_B8G8R8A8_UNORM, .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, .imageExtent = {w, h},
        .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = 1};
    VkResult result = vkCreateSwapchainKHR(vk.dev, &ci, NULL, &o->swapchain);
    if (is_missing_memory(result)) return false;
    vk_check(result, "vkCreateSwapchainKHR");
    VkImage images[MAX_IMAGES];
    o->count = MAX_IMAGES;
    result = vkGetSwapchainImagesKHR(vk.dev, o->swapchain, &o->count, images);
    if (is_missing_memory(result)) {
        vkDestroySwapchainKHR(vk.dev, o->swapchain, NULL);
        return false;
    }
    vk_check(result, "vkGetSwapchainImagesKHR");
    for (uint32_t i = 0; i < o->count; i++) {
        o->image[i] = (struct image){VK_FORMAT_B8G8R8A8_UNORM, w, h, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, images[i], NULL};
        create_view(&o->image[i]);
    }
    return true;
}

static VkCommandBuffer record_timestamp(const struct output *o, bool is_start) {
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = 1};
    VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT};
    VkCommandBuffer c;
    VK(vkAllocateCommandBuffers(vk.dev, &ai, &c));
    VK(vkBeginCommandBuffer(c, &bi));
    if (is_start) vkCmdResetQueryPool(c, o->start_and_end, 0, 2);
    vkCmdWriteTimestamp2(c, is_start ? VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, o->start_and_end, is_start ? 0 : 1);
    VK(vkEndCommandBuffer(c));
    return c;
}

enough_memory vk_open_output(struct output *o, uint32_t w, uint32_t h) {
    o->out_of_date = o->suboptimal = false;
    if (is_on_a_monitor(o)) {
        if (!open_swapchain(o, w, h)) return false;
    } else {
        o->count = 1;
        o->image[0] = (struct image){VK_FORMAT_B8G8R8A8_UNORM, w, h, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, NULL, NULL};
        o->memory = vk_allocate(o->image, 1, NULL);
    }
    VkQueryPoolCreateInfo qp = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2};
    VK(vkCreateQueryPool(vk.dev, &qp, NULL, &o->start_and_end));
    o->frames = 0;
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = o->count};
    for (int i = 0; i < RECORDINGS_OF_AN_IMAGE; i++) VK(vkAllocateCommandBuffers(vk.dev, &ai, o->recording[i]));
    o->variant = 0;
    o->write_start = record_timestamp(o, true);
    o->write_end = record_timestamp(o, false);
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
    VkSemaphoreCreateInfo si = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (uint32_t i = 0; i < o->count; i++) VK(vkCreateFence(vk.dev, &fi, NULL, &o->gpu_is_done[i]));
    for (uint32_t i = 0; is_on_a_monitor(o) && i < o->count; i++) VK(vkCreateSemaphore(vk.dev, &si, NULL, &o->rendered[i]));
    for (uint32_t i = 0; is_on_a_monitor(o) && i <= o->count; i++) VK(vkCreateSemaphore(vk.dev, &si, NULL, &o->acquired[i]));
    return true;
}

void vk_close_output(struct output *o) {
    VK(vkDeviceWaitIdle(vk.dev));
    if (is_on_a_monitor(o)) {
        for (uint32_t i = 0; i < o->count; i++) vkDestroyImageView(vk.dev, o->image[i].view, NULL);
        vkDestroySwapchainKHR(vk.dev, o->swapchain, NULL);
    } else {
        vk_destroy_images(o->image, 1);
        vkFreeMemory(vk.dev, o->memory, NULL);
    }
    vkDestroyQueryPool(vk.dev, o->start_and_end, NULL);
    for (int i = 0; i < RECORDINGS_OF_AN_IMAGE; i++) vkFreeCommandBuffers(vk.dev, pool, o->count, o->recording[i]);
    vkFreeCommandBuffers(vk.dev, pool, 2, (VkCommandBuffer[]){o->write_start, o->write_end});
    for (uint32_t i = 0; i < o->count; i++) vkDestroyFence(vk.dev, o->gpu_is_done[i], NULL);
    for (uint32_t i = 0; is_on_a_monitor(o) && i < o->count; i++) vkDestroySemaphore(vk.dev, o->rendered[i], NULL);
    for (uint32_t i = 0; is_on_a_monitor(o) && i <= o->count; i++) vkDestroySemaphore(vk.dev, o->acquired[i], NULL);
    o->count = 0;
}

static VkShaderModule shader(const uint32_t *code, size_t size) {
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
    VkShaderModule m;
    VK(vkCreateShaderModule(vk.dev, &ci, NULL, &m));
    return m;
}

VkPipeline vk_pipeline(const struct pipeline *p) {
    VkPipelineShaderStageCreateInfo stages[] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = shader(p->vert, p->vert_size), .pName = "main",
         .pSpecializationInfo = &p->constants},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = shader(p->frag, p->frag_size), .pName = "main",
         .pSpecializationInfo = &p->constants}};
    VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = p->topology,
                                                 .primitiveRestartEnable = p->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .cullMode = p->cull, .frontFace = p->front, .lineWidth = 1};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineColorBlendAttachmentState write = {p->blend_new || p->blend_old, p->blend_new, p->blend_old, VK_BLEND_OP_ADD,
                                                 VK_BLEND_FACTOR_ONE, p->blend_old, VK_BLEND_OP_ADD, .colorWriteMask = 15};
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &write};
    VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dynamic};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &p->format};
    VkGraphicsPipelineCreateInfo ci = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs,
        .pMultisampleState = &ms, .pColorBlendState = &cb, .pDynamicState = &ds, .layout = p->layout};
    VkPipeline pipeline;
    if (vkCreateGraphicsPipelines(vk.dev, NULL, 1, &ci, NULL, &pipeline)) pipeline = NULL;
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
    VK(vkQueueSubmit2(queue, 1, &si, NULL));
    VK(vkQueueWaitIdle(queue));
    vkFreeCommandBuffers(vk.dev, pool, 1, &c);
}

VkCommandBuffer vk_begin(struct output *o, uint32_t i) {
    VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VkCommandBuffer c = o->recording[o->variant][i];
    VK(vkBeginCommandBuffer(c, &bi));
    return c;
}

void vk_end(struct output *o, uint32_t i) {
    VkCommandBuffer c = o->recording[o->variant][i];
    vk_barrier(c, o->image[i].image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               is_on_a_monitor(o) ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VK(vkEndCommandBuffer(c));
}

void vk_label(VkCommandBuffer c, const char *name) {
    VkDebugUtilsLabelEXT l = {VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT, .pLabelName = name};
    if (!begin_label) return;
    if (name) begin_label(c, &l); else end_label(c);
}

void vk_barrier(VkCommandBuffer c, VkImage image, VkImageLayout from, VkImageLayout to) {
    const VkPipelineStageFlags2 color = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                shaders = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                previous_frame_reads_or_image_arrives = shaders | color;
    VkPipelineStageFlags2 stage[2] = {0};
    VkAccessFlags2 access[2] = {0};
    for (int i = 0; i < 2; i++)
        switch (i ? to : from) {
        case VK_IMAGE_LAYOUT_UNDEFINED: stage[i] = previous_frame_reads_or_image_arrives; break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            stage[i] = color; access[i] = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT; break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: stage[i] = shaders; access[i] = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT; break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: stage[i] = VK_PIPELINE_STAGE_2_COPY_BIT; access[i] = VK_ACCESS_2_TRANSFER_WRITE_BIT; break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: stage[i] = VK_PIPELINE_STAGE_2_COPY_BIT; access[i] = VK_ACCESS_2_TRANSFER_READ_BIT; break;
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR: break;
        default: die("no barrier for this image layout");
        }
    VkImageMemoryBarrier2 b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, NULL, stage[0], access[0], stage[1], access[1], from, to,
                               VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image,
                               {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1}};
    VkDependencyInfo d = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &b};
    vkCmdPipelineBarrier2(c, &d);
}

void vk_begin_rendering(VkCommandBuffer c, const struct image *target, VkAttachmentLoadOp load) {
    VkRenderingAttachmentInfo a = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = target->view,
                                   .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .loadOp = load, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    VkRect2D area = {{0, 0}, {target->w, target->h}};
    VkViewport vp = {0, 0, target->w, target->h, 0, 1};
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &a};
    vkCmdBeginRendering(c, &ri);
    vkCmdSetViewport(c, 0, 1, &vp);
    vkCmdSetScissor(c, 0, 1, &area);
}

enum { LONG_ENOUGH_TO_SEE_RETURNED_IMAGES_NS = 100000 };

static int acquire_from_swapchain(struct output *o) {
    uint32_t i;
    VkSemaphore *spare = &o->acquired[o->count], arrives = *spare;
    VkResult r = vkAcquireNextImageKHR(vk.dev, o->swapchain, LONG_ENOUGH_TO_SEE_RETURNED_IMAGES_NS, arrives, NULL, &i);
    if (r == VK_NOT_READY || r == VK_TIMEOUT) return NO_IMAGE;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { o->out_of_date = true; return NO_IMAGE; }
    if (r == VK_SUBOPTIMAL_KHR) o->suboptimal = true; else vk_check(r, "vkAcquireNextImageKHR");
    *spare = o->acquired[i];
    o->acquired[i] = arrives;
    return i;
}

int vk_acquire(struct output *o) {
    int i = is_on_a_monitor(o) ? acquire_from_swapchain(o) : 0;
    if (i != NO_IMAGE) VK(vkWaitForFences(vk.dev, 1, &o->gpu_is_done[i], 1, UINT64_MAX));
    return i;
}

void vk_submit(struct output *o, uint32_t i) {
    VK(vkResetFences(vk.dev, 1, &o->gpu_is_done[i]));
    VkSemaphoreSubmitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = o->acquired[i], .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT};
    VkSemaphoreSubmitInfo signal = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = o->rendered[i], .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
    bool timed = !is_on_a_monitor(o) || o->frames % FRAMES_BETWEEN_TIMED_ONES == 0;
    o->frames++;
    VkCommandBufferSubmitInfo ci[] = {{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = o->write_start},
                                      {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = o->recording[o->variant][i]},
                                      {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = o->write_end}};
    uint32_t semaphores = is_on_a_monitor(o) ? 1 : 0;
    VkSubmitInfo2 si = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2, .waitSemaphoreInfoCount = semaphores, .pWaitSemaphoreInfos = &wait,
                        .commandBufferInfoCount = timed ? 3 : 1, .pCommandBufferInfos = timed ? ci : ci + 1,
                        .signalSemaphoreInfoCount = semaphores, .pSignalSemaphoreInfos = &signal};
    VK(vkQueueSubmit2(queue, 1, &si, o->gpu_is_done[i]));
    if (!is_on_a_monitor(o)) return;
    VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &o->rendered[i],
                           .swapchainCount = 1, .pSwapchains = &o->swapchain, .pImageIndices = &i};
    VkResult r = vkQueuePresentKHR(queue, &pi);
    if (r == VK_SUBOPTIMAL_KHR) o->suboptimal = true;
    else if (r == VK_ERROR_OUT_OF_DATE_KHR) o->out_of_date = true;
    else vk_check(r, "vkQueuePresentKHR");
}

double vk_wait_for_gpu_ms(struct output *o, uint32_t i) {
    VK(vkWaitForFences(vk.dev, 1, &o->gpu_is_done[i], 1, UINT64_MAX));
    return vk_gpu_ms(o);
}

double vk_gpu_ms(struct output *o) {
    uint64_t t[2];
    if (!o->frames || vkGetQueryPoolResults(vk.dev, o->start_and_end, 0, 2, sizeof t, t, sizeof *t, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return GPU_TIME_UNKNOWN;
    return (t[1] - t[0]) * ns_per_tick * 1e-6;
}

void vk_read(struct output *o, VkCommandBuffer c, VkBuffer to) {
    VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {o->image[0].w, o->image[0].h, 1}};
    vkCmdCopyImageToBuffer(c, o->image[0].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, 1, &copy);
}
