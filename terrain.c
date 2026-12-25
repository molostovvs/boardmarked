#include "terrain.h"
#include "grid.h"
#include "vk.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { TEX = 1024, SMOOTH = 64, SPOT_W = 82, SPOT_H = 35 };
enum { ROW_INDICES = (BAND + 1) * 2 + 1, INDICES = (ROWS - 1) * ROW_INDICES };

static const uint32_t scene_vert[] = {
#include "scene.vert.inc"
}, scene_frag[] = {
#include "scene.frag.inc"
}, full_vert[] = {
#include "full.vert.inc"
}, small_frag[] = {
#include "small.frag.inc"
}, post_frag[] = {
#include "post.frag.inc"
};

// A small terrain is blurred to the glow, then the full-size terrain is drawn with it straight to the output.
// The images before FILES come from terrain.bin, in this order: heights, their mip levels 4 and 5, light spots.
enum { HEIGHT, SMOOTHED, SPOTS, FILES, SMALL = FILES, BLURRED, GLOW, WIDE_ACROSS, WIDE, IMAGES };
static struct image images[IMAGES];

// The first four members are the constants of post.frag, in the order of its constant_id.
enum { SHRINK, BLUR, COMBINE };
enum { SOURCES = 3 };
static const struct pass { int32_t mode; float dx, dy, sigma; int source[SOURCES], target; } passes[] = {
    {BLUR, 1, 0, 1.5f, {SMALL, SMALL, SMALL}, BLURRED},
    {SHRINK, 0, 0, 1.79f, {SMALL, SMALL, SMALL}, WIDE_ACROSS},
    {BLUR, 0, 1, 1.79f, {WIDE_ACROSS, WIDE_ACROSS, WIDE_ACROSS}, WIDE},
    {COMBINE, 0, 1, 1.5f, {BLURRED, SMALL, WIDE}, GLOW},
};
enum { PASSES = sizeof passes / sizeof *passes };

struct frame { float offset[4][2]; };       // layer drift, in texture units, wrapped to 0..1

static VkBuffer indices, frames;
static char *frame_data;
static VkDeviceSize frame_stride;
static VkDeviceMemory memory;
static VkSampler repeat, clamp;
static VkPipelineLayout layout;
static VkDescriptorSet set, pass_set[PASSES], glow_set;
static VkPipeline backdrop, scene, small, post[PASSES];

// The staging buffer is small because the kernel clears all of it on every start.
enum { STAGING = 1 << 20 };
static VkBuffer staging;
static char *staging_data;
static uint32_t staged;
static VkCommandBuffer copies;

static uint32_t stage(uint32_t bytes) {
    if (staged + bytes > STAGING) {
        vk_end_once(copies);
        copies = vk_begin_once();
        staged = 0;
    }
    uint32_t at = staged;
    staged += (bytes + 7) & ~7u;            // copies start at a multiple of the texel size
    return at;
}

// Fills the images that come from terrain.bin and the index buffer.
static void upload(void) {
    staging = vk_buffer(STAGING, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    VkDeviceMemory staging_memory = vk_map(staging, (void **)&staging_data);
    staged = 0;
    copies = vk_begin_once();
    FILE *f = fopen("terrain.bin", "rb");
    if (!f) die("terrain.bin");
    setbuf(f, NULL);
    for (int i = 0; i < FILES; i++) {
        struct image *im = &images[i];
        vk_barrier(copies, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        for (uint32_t l = 0; l < im->levels; l++) {
            uint32_t w = im->w >> l, h = im->h >> l, row = w * (i == SPOTS ? 1 : 8), rows = STAGING / row;
            for (uint32_t y = 0; y < h; y += rows) {
                if (rows > h - y) rows = h - y;
                uint32_t at = stage(rows * row);
                if (fread(staging_data + at, row, rows, f) != rows) die("bad terrain.bin");
                VkBufferImageCopy copy = {.bufferOffset = at, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1},
                                          .imageOffset = {0, y, 0}, .imageExtent = {w, rows, 1}};
                vkCmdCopyBufferToImage(copies, staging, im->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            }
        }
        vk_barrier(copies, im->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    if (fgetc(f) != EOF) die("bad terrain.bin");
    fclose(f);

    // One strip per row of a band. Each screen column has a fixed x, so painting far rows first hides what nearer
    // terrain covers without a depth buffer. A cell can fold over itself: right to left from the far vertex, its
    // nearer triangle comes last.
    uint32_t at = stage(INDICES * 2);
    uint16_t *q = (uint16_t *)(staging_data + at);
    for (int r = ROWS - 2; r >= 0; r--) {
        for (int c = BAND; c >= 0; c--) { *q++ = (r + 1) * (BAND + 1) + c; *q++ = r * (BAND + 1) + c; }
        *q++ = 0xffff;
    }
    vkCmdCopyBuffer(copies, staging, indices, 1, &(VkBufferCopy){at, 0, INDICES * 2});
    vk_end_once(copies);
    vkDestroyBuffer(vk.dev, staging, NULL);
    vkFreeMemory(vk.dev, staging_memory, NULL);
}

static VkSampler sampler(VkSamplerAddressMode mode) {
    VkSamplerCreateInfo ci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR,
                              .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR, .addressModeU = mode, .addressModeV = mode, .maxLod = VK_LOD_CLAMP_NONE};
    VkSampler s;
    VK(vkCreateSampler(vk.dev, &ci, NULL, &s));
    return s;
}

static void write_image(VkDescriptorSet to, uint32_t binding, VkSampler s, const struct image *im) {
    VkDescriptorImageInfo info = {s, im->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = to, .dstBinding = binding, .descriptorCount = 1,
                              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &info};
    vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
}

static void create_descriptors(void) {
    const VkShaderStageFlags V = VK_SHADER_STAGE_VERTEX_BIT, F = VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkDescriptorType IMAGE = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding b[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, V, NULL}, {1, IMAGE, 1, V, NULL}, {2, IMAGE, 1, V, NULL}, {3, IMAGE, 1, V | F, NULL}},
        sources[] = {{0, IMAGE, 1, F, NULL}, {1, IMAGE, 1, F, NULL}, {2, IMAGE, 1, F, NULL}};
    VkDescriptorSetLayoutCreateInfo li[] = {
        {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 4, .pBindings = b},
        {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = SOURCES, .pBindings = sources}};
    enum { SETS = 2 + PASSES };
    VkDescriptorSetLayout sl[SETS];
    VK(vkCreateDescriptorSetLayout(vk.dev, &li[0], NULL, &sl[0]));
    VK(vkCreateDescriptorSetLayout(vk.dev, &li[1], NULL, &sl[1]));
    for (int i = 2; i < SETS; i++) sl[i] = sl[1];
    VkPushConstantRange size = {V | F, 0, 8};
    VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 2, .pSetLayouts = sl,
                                     .pushConstantRangeCount = 1, .pPushConstantRanges = &size};
    VK(vkCreatePipelineLayout(vk.dev, &pi, NULL, &layout));
    VkDescriptorPoolSize ps[] = {{IMAGE, 3 + (SETS - 1) * SOURCES}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}};
    VkDescriptorPoolCreateInfo di = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = SETS, .poolSizeCount = 2, .pPoolSizes = ps};
    VkDescriptorPool pool;
    VK(vkCreateDescriptorPool(vk.dev, &di, NULL, &pool));
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool, .descriptorSetCount = SETS, .pSetLayouts = sl};
    VkDescriptorSet sets[SETS];
    VK(vkAllocateDescriptorSets(vk.dev, &ai, sets));
    set = sets[0];
    glow_set = sets[1];
    memcpy(pass_set, sets + 2, sizeof pass_set);

    frame_stride = 256;             // no device may ask for a larger uniform buffer alignment
    frames = vk_buffer(frame_stride * MAX_OUTPUTS, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    vk_map(frames, (void **)&frame_data);
    VkDescriptorBufferInfo info = {frames, 0, sizeof(struct frame)};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 0, .descriptorCount = 1,
                              .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &info};
    vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
    repeat = sampler(VK_SAMPLER_ADDRESS_MODE_REPEAT);
    clamp = sampler(VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
}

static VkFormat format(int i) {
    return i == HEIGHT || i == SMOOTHED ? VK_FORMAT_R16G16B16A16_SFLOAT : i == SPOTS ? VK_FORMAT_R8_UNORM
         : i == GLOW ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R16_SFLOAT;
}

static void create_pipelines(void) {
    static const VkSpecializationMapEntry columns = {0, 0, 4};
    static const int32_t small_columns = SMALL_COLS, no_columns = 0;
    struct pipeline p = {.vert = scene_vert, .vert_size = sizeof scene_vert, .frag = scene_frag, .frag_size = sizeof scene_frag,
                         .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, .format = VK_FORMAT_B8G8R8A8_UNORM, .layout = layout};
    scene = vk_pipeline(&p);
    p.constants = (VkSpecializationInfo){1, &columns, 4, &no_columns};
    backdrop = vk_pipeline(&p);
    p.frag = small_frag;
    p.frag_size = sizeof small_frag;
    p.constants = (VkSpecializationInfo){1, &columns, 4, &small_columns};
    p.format = format(SMALL);
    small = vk_pipeline(&p);

    static const VkSpecializationMapEntry e[] = {{0, offsetof(struct pass, mode), 4}, {1, offsetof(struct pass, dx), 4},
        {2, offsetof(struct pass, dy), 4}, {3, offsetof(struct pass, sigma), 4}};
    for (int i = 0; i < PASSES; i++)
        post[i] = vk_pipeline(&(struct pipeline){.vert = full_vert, .vert_size = sizeof full_vert, .frag = post_frag, .frag_size = sizeof post_frag,
            .constants = {4, e, sizeof *passes, &passes[i]}, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .format = format(passes[i].target), .layout = layout});
}

void terrain_open(void) {
    create_descriptors();
    create_pipelines();
}

static void begin_image(VkCommandBuffer c, const struct image *im, VkAttachmentLoadOp load) {
    vk_barrier(c, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_begin_rendering(c, im, load);
}

static void end_image(VkCommandBuffer c, const struct image *im) {
    vkCmdEndRendering(c);
    vk_barrier(c, im->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static void draw_terrain(VkCommandBuffer c, VkPipeline pipeline, const struct image *to, int columns) {
    float size[2] = {to->w, to->h};
    vkCmdPushConstants(c, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof size, size);
    if (pipeline == scene) {
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, backdrop);
        vkCmdDraw(c, 3, 1, 0, 0);       // glow where no terrain is
    }
    vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdDrawIndexed(c, INDICES, (columns - 2) / BAND + 1, 0, 0, 0);
}

static void record(uint32_t output) {
    const struct image *out = &vk.out[output];
    VkCommandBuffer c = vk_begin(output);
    vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 1, &(uint32_t){output * frame_stride});
    vkCmdBindIndexBuffer(c, indices, 0, VK_INDEX_TYPE_UINT16);

    vk_label(c, "small");
    begin_image(c, &images[SMALL], VK_ATTACHMENT_LOAD_OP_CLEAR);
    draw_terrain(c, small, &images[SMALL], SMALL_COLS);
    end_image(c, &images[SMALL]);
    vk_label(c, NULL);

    vk_label(c, "bloom");
    for (int i = 0; i < PASSES; i++) {
        begin_image(c, &images[passes[i].target], VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, post[i]);
        vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &pass_set[i], 0, NULL);
        vkCmdDraw(c, 3, 1, 0, 0);
        end_image(c, &images[passes[i].target]);
    }
    vk_label(c, NULL);

    vk_label(c, "terrain");
    vk_barrier(c, out->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_begin_rendering(c, out, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &glow_set, 0, NULL);
    draw_terrain(c, scene, out, COLS);
    vkCmdEndRendering(c);
    vk_label(c, NULL);
    vk_end(output);
}

void terrain_start(uint32_t w, uint32_t h) {
    static const struct { uint32_t w, h, levels; } file[FILES] = {{TEX, TEX, 1}, {SMOOTH, SMOOTH, 2}, {SPOT_W, SPOT_H, 1}};
    static const int divisor[IMAGES] = {[SMALL] = 4, 4, 4, 16, 16};
    for (int i = 0; i < IMAGES; i++)
        images[i] = i < FILES
            ? (struct image){format(i), file[i].w, file[i].h, file[i].levels, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0, 0}
            : (struct image){format(i), w / divisor[i], h / divisor[i], 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 0, 0};
    indices = vk_buffer(INDICES * 2, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    memory = vk_allocate(images, IMAGES, indices);
    upload();
    write_image(set, 1, repeat, &images[HEIGHT]);
    write_image(set, 2, repeat, &images[SMOOTHED]);
    write_image(set, 3, clamp, &images[SPOTS]);

    for (int k = 0; k < SOURCES; k++) {
        write_image(glow_set, k, clamp, &images[GLOW]);
        for (int i = 0; i < PASSES; i++) write_image(pass_set[i], k, clamp, &images[passes[i].source[k]]);
    }

    vk_open_outputs(w, h);
    for (uint32_t i = 0; i < vk.count; i++) record(i);
}

void terrain_stop(void) {
    vk_close_outputs();
    vk_destroy_images(images, IMAGES);
    vkDestroyBuffer(vk.dev, indices, NULL);
    vkFreeMemory(vk.dev, memory, NULL);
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
