#include "terrain.h"
#include "grid.h"
#include "vk.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { TEX = 1024, SMOOTH = 64, SPOT_W = 82, SPOT_H = 35 };
// terrain.bin: heights, their mip levels 4 and 5, light spots
enum { HEIGHT_BYTES = TEX * TEX * 8, SMOOTH_BYTES = SMOOTH * SMOOTH * 8, SPOT_BYTES = SPOT_W * SPOT_H,
       FILE_BYTES = HEIGHT_BYTES + SMOOTH_BYTES * 5 / 4 + SPOT_BYTES };
enum { ROW_INDICES = (BAND + 1) * 2 + 1, INDICES = (ROWS - 1) * ROW_INDICES, BANDS = (COLS - 2) / BAND + 1 };
#define INDEX_OFFSET ((FILE_BYTES + 3) & ~3)

static const uint32_t scene_vert[] = {
#include "scene.vert.inc"
}, scene_frag[] = {
#include "scene.frag.inc"
}, full_vert[] = {
#include "full.vert.inc"
}, post_frag[] = {
#include "post.frag.inc"
}, composite_frag[] = {
#include "composite.frag.inc"
};

// The terrain is drawn into the output image, which the composite then replaces in place.
enum { OUTPUT = -1, QUARTER, BLUR, GLOW, WIDE, WIDE_BLUR, TARGETS };
static const int divisor[TARGETS] = {4, 4, 4, 16, 16};
static struct image target[TARGETS];

// The first four members are the constants of post.frag, in the order of its constant_id.
enum { SHRINK_SCENE, SHRINK, GAUSS, COMBINE };
enum { SOURCES = 3 };
static const struct pass { int32_t mode; float dx, dy, sigma; int source[SOURCES], target; } passes[] = {
    {SHRINK_SCENE, 0, 0, 1, {OUTPUT, OUTPUT, OUTPUT}, QUARTER},
    {SHRINK, 0, 0, 1, {QUARTER, QUARTER, QUARTER}, WIDE},
    {GAUSS, 1, 0, 1.79f, {WIDE, WIDE, WIDE}, WIDE_BLUR},
    {GAUSS, 0, 1, 1.79f, {WIDE_BLUR, WIDE_BLUR, WIDE_BLUR}, WIDE},
    {GAUSS, 1, 0, 1.5f, {QUARTER, QUARTER, QUARTER}, BLUR},
    {COMBINE, 0, 1, 1.5f, {BLUR, QUARTER, WIDE}, GLOW},
    {-1, 0, 0, 1, {GLOW, GLOW, GLOW}, OUTPUT},      // composite.frag
};
enum { PASSES = sizeof passes / sizeof *passes };

struct frame { float offset[4][2]; };       // layer drift, in texture units, wrapped to 0..1

static struct image height = {VK_FORMAT_R16G16B16A16_SFLOAT, TEX, TEX, 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0, 0},
                    smooth = {VK_FORMAT_R16G16B16A16_SFLOAT, SMOOTH, SMOOTH, 2, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0, 0},
                    spots = {VK_FORMAT_R8_UNORM, SPOT_W, SPOT_H, 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0, 0};
static VkBuffer indices, frames;
static char *frame_data;
static VkDeviceSize frame_stride;
static VkDeviceMemory target_memory;
static VkSampler repeat, clamp;
static VkPipelineLayout layout;
static VkDescriptorSet set, pass_set[MAX_OUTPUTS][PASSES];
static VkPipeline scene, post[PASSES];

static void upload(void) {
    VkBuffer staging = vk_buffer(INDEX_OFFSET + INDICES * 2, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    char *data;
    VkDeviceMemory memory = vk_map(staging, (void **)&data);
    FILE *f = fopen("terrain.bin", "rb");
    if (!f) die("terrain.bin");
    if (fread(data, 1, FILE_BYTES + 1, f) != FILE_BYTES) die("bad terrain.bin");
    fclose(f);

    // One strip per row of a band. Each screen column has a fixed x, so painting far rows first hides what nearer
    // terrain covers without a depth buffer. A cell can fold over itself: right to left from the far vertex, its
    // nearer triangle comes last.
    uint16_t *q = (uint16_t *)(data + INDEX_OFFSET);
    for (int r = ROWS - 2; r >= 0; r--) {
        for (int c = BAND; c >= 0; c--) { *q++ = (r + 1) * (BAND + 1) + c; *q++ = r * (BAND + 1) + c; }
        *q++ = 0xffff;
    }

    struct image images[] = {height, smooth, spots};
    indices = vk_buffer(INDICES * 2, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    vk_allocate(images, 3, indices);
    height = images[0]; smooth = images[1]; spots = images[2];
    VkCommandBuffer c = vk_begin_once();
    VkDeviceSize at = 0;
    for (int i = 0; i < 3; i++) {
        struct image *im = &images[i];
        vk_barrier(c, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        for (uint32_t l = 0; l < im->levels; l++) {
            uint32_t w = im->w >> l, h = im->h >> l;
            VkBufferImageCopy copy = {.bufferOffset = at, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, .imageExtent = {w, h, 1}};
            vkCmdCopyBufferToImage(c, staging, im->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            at += (VkDeviceSize)w * h * (im->format == VK_FORMAT_R8_UNORM ? 1 : 8);
        }
        vk_barrier(c, im->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    vkCmdCopyBuffer(c, staging, indices, 1, &(VkBufferCopy){INDEX_OFFSET, 0, INDICES * 2});
    vk_end_once(c);
    vkDestroyBuffer(vk.dev, staging, NULL);
    vkFreeMemory(vk.dev, memory, NULL);
}

static VkSampler sampler(VkSamplerAddressMode mode) {
    VkSamplerCreateInfo ci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR,
                              .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR, .addressModeU = mode, .addressModeV = mode, .maxLod = VK_LOD_CLAMP_NONE};
    VkSampler s;
    VK(vkCreateSampler(vk.dev, &ci, NULL, &s));
    return s;
}

static void write_image(VkDescriptorSet to, uint32_t binding, VkSampler s, const struct image *im) {
    VkDescriptorImageInfo info = {s, im->view, s ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = to, .dstBinding = binding, .descriptorCount = 1,
                              .descriptorType = s ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, .pImageInfo = &info};
    vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
}

static void create_descriptors(void) {
    const VkShaderStageFlags V = VK_SHADER_STAGE_VERTEX_BIT, F = VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkDescriptorType IMAGE = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding b[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, V, NULL}, {1, IMAGE, 1, V, NULL}, {2, IMAGE, 1, V, NULL}, {3, IMAGE, 1, F, NULL}},
        sources[] = {{0, IMAGE, 1, F, NULL}, {1, IMAGE, 1, F, NULL}, {2, IMAGE, 1, F, NULL},
                     {SOURCES, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1, F, NULL}};
    VkDescriptorSetLayoutCreateInfo li[] = {
        {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 4, .pBindings = b},
        {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = SOURCES + 1, .pBindings = sources}};
    enum { SETS = 1 + MAX_OUTPUTS * PASSES };
    VkDescriptorSetLayout sl[SETS];
    VK(vkCreateDescriptorSetLayout(vk.dev, &li[0], NULL, &sl[0]));
    VK(vkCreateDescriptorSetLayout(vk.dev, &li[1], NULL, &sl[1]));
    for (int i = 2; i < SETS; i++) sl[i] = sl[1];
    VkPushConstantRange size = {V | F, 0, 8};
    VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 2, .pSetLayouts = sl,
                                     .pushConstantRangeCount = 1, .pPushConstantRanges = &size};
    VK(vkCreatePipelineLayout(vk.dev, &pi, NULL, &layout));
    VkDescriptorPoolSize ps[] = {{IMAGE, 3 + SETS * SOURCES}, {VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, SETS}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}};
    VkDescriptorPoolCreateInfo di = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = SETS, .poolSizeCount = 3, .pPoolSizes = ps};
    VkDescriptorPool pool;
    VK(vkCreateDescriptorPool(vk.dev, &di, NULL, &pool));
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool, .descriptorSetCount = SETS, .pSetLayouts = sl};
    VkDescriptorSet sets[SETS];
    VK(vkAllocateDescriptorSets(vk.dev, &ai, sets));
    set = sets[0];
    memcpy(pass_set, sets + 1, sizeof pass_set);

    frame_stride = 256;             // no device may ask for a larger uniform buffer alignment
    frames = vk_buffer(frame_stride * MAX_OUTPUTS, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    vk_map(frames, (void **)&frame_data);
    VkDescriptorBufferInfo info = {frames, 0, sizeof(struct frame)};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 0, .descriptorCount = 1,
                              .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &info};
    vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
    repeat = sampler(VK_SAMPLER_ADDRESS_MODE_REPEAT);
    clamp = sampler(VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    write_image(set, 1, repeat, &height);
    write_image(set, 2, repeat, &smooth);
    write_image(set, 3, clamp, &spots);
}

static VkFormat target_format(int i) { return i == OUTPUT ? VK_FORMAT_B8G8R8A8_UNORM : i == GLOW ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R16_SFLOAT; }

static void create_pipelines(void) {
    scene = vk_pipeline(&(struct pipeline){.vert = scene_vert, .vert_size = sizeof scene_vert, .frag = scene_frag, .frag_size = sizeof scene_frag,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, .format = target_format(OUTPUT), .layout = layout});
    static const VkSpecializationMapEntry e[] = {{0, offsetof(struct pass, mode), 4}, {1, offsetof(struct pass, dx), 4},
        {2, offsetof(struct pass, dy), 4}, {3, offsetof(struct pass, sigma), 4}};
    for (int i = 0; i < PASSES; i++)
        post[i] = vk_pipeline(&(struct pipeline){.vert = full_vert, .vert_size = sizeof full_vert,
            .frag = passes[i].target == OUTPUT ? composite_frag : post_frag,
            .frag_size = passes[i].target == OUTPUT ? sizeof composite_frag : sizeof post_frag,
            .constants = {passes[i].target == OUTPUT ? 0 : 4, e, sizeof *passes, &passes[i]},
            .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, .format = target_format(passes[i].target), .layout = layout});
}

void terrain_open(void) {
    upload();
    create_descriptors();
    create_pipelines();
}

static void record(uint32_t output) {
    const struct image *out = &vk.out[output];
    VkCommandBuffer c = vk_begin(output);
    float size[2] = {out->w, out->h};
    vkCmdPushConstants(c, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof size, size);
    vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 1, &(uint32_t){output * frame_stride});

    vk_label(c, "terrain");
    vk_barrier(c, out->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_begin_rendering(c, out, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_CLEAR);
    vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, scene);
    vkCmdBindIndexBuffer(c, indices, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(c, INDICES, BANDS, 0, 0, 0);
    vkCmdEndRendering(c);
    vk_barrier(c, out->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_label(c, NULL);

    vk_label(c, "bloom");
    for (int i = 0; i < PASSES; i++) {
        if (passes[i].target == OUTPUT) {
            vk_label(c, NULL);
            vk_label(c, "composite");
            vk_barrier(c, out->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR);
            vk_begin_rendering(c, out, VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR, VK_ATTACHMENT_LOAD_OP_LOAD);
        } else {
            vk_barrier(c, target[passes[i].target].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            vk_begin_rendering(c, &target[passes[i].target], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        }
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, post[i]);
        vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &pass_set[output][i], 0, NULL);
        vkCmdDraw(c, 3, 1, 0, 0);
        vkCmdEndRendering(c);
        if (passes[i].target != OUTPUT) vk_barrier(c, target[passes[i].target].image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    vk_label(c, NULL);
    vk_end(output, VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR);
}

void terrain_open_outputs(uint32_t w, uint32_t h) {
    vk_open_outputs(w, h, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT);
    for (int i = 0; i < TARGETS; i++)
        target[i] = (struct image){target_format(i), w / divisor[i], h / divisor[i], 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 0, 0};
    target_memory = vk_allocate(target, TARGETS, NULL);
    for (uint32_t o = 0; o < vk.count; o++) {
        for (int i = 0; i < PASSES; i++) {
            for (int k = 0; k < SOURCES; k++) {
                int from = passes[i].source[k];
                write_image(pass_set[o][i], k, clamp, from == OUTPUT ? &vk.out[o] : &target[from]);
            }
            write_image(pass_set[o][i], SOURCES, NULL, &vk.out[o]);
        }
        record(o);
    }
}

void terrain_close_outputs(void) {
    vk_close_outputs();
    vk_destroy_images(target, TARGETS);
    vkFreeMemory(vk.dev, target_memory, NULL);
}

void terrain_set_time(uint32_t output, double t) {
    // world units per second; long swells move faster than short ones, like deep water
    static const double vel[4][2] = {{0.10, -0.42}, {-0.16, -0.30}, {0.14, -0.16}, {-0.05, -0.36}};
    struct frame f;
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 2; k++) {
            double o = vel[i][k] * t / (3072 * 0.06);
            f.offset[i][k] = (float)(o - floor(o));
        }
    memcpy(frame_data + output * frame_stride, &f, sizeof f);
}
