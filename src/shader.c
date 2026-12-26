#include "compile.h"
#include "vk.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#define STBI_NO_STDIO
#include <stb_image.h>

enum { MAX_PICTURES = 16, MAX_FILE_BYTES = 64 << 20, MAX_DECODED_BYTES = 256 << 20 };
enum { MAX_LIST = BUFFERS * 2 + MAX_PICTURES + 1 };

struct bm_frame_and_draws {
    float date[4];
    float time, step, rate;
    int32_t number;
    float light, unused[3];
    union { float f; int32_t i; } params[MAX_PARAMS][4];
    VkDrawIndirectCommand draw[MAX_PASSES];
};
enum { LARGEST_OFFSET_ALIGNMENT = 256 };
enum { FRAME_STRIDE = (sizeof(struct bm_frame_and_draws) + LARGEST_OFFSET_ALIGNMENT - 1) & -LARGEST_OFFSET_ALIGNMENT };

struct bm_pass { float resolution[3], mark_loops, channel_resolution[CHANNELS][4]; };

struct buffer {
    bool used, reads_itself, needs_previous_frame, mips;
    int first_pass, last_pass;
    struct image image[2];
    VkImageView view_of_largest_level[2];
};

struct picture { char file[128]; unsigned char *data; int size, w, h; bool mips; struct image image; };

struct shader_scene {
    struct scene scene;
    struct scene_info info;
    struct passes passes;
    bool reads[MAX_PASSES][CHANNELS];
    struct buffer buffer[BUFFERS];
    struct picture picture[MAX_PICTURES];
    int picture_count, picture_of[MAX_PASSES][CHANNELS];
    bool alternates, needs_black, has_still_passes;
    struct image black;

    VkPipeline pipeline[MAX_PASSES];
    VkDescriptorSetLayout set_layout;
    VkPipelineLayout layout;
    VkDescriptorPool pool;
    VkDescriptorSet set[MAX_PASSES][2];
    VkSampler sampler_by_filter_and_wrap[3][2];
    VkBuffer frames;
    VkDeviceMemory frame_memory, kept_memory, memory;
    char *frame_data;

    struct output *out;
    uint32_t kept_for_w, kept_for_h;
    bool restart_frame_number;
    int64_t first_frame;
    int variant;
    double light_of_still_passes;
};

static const uint32_t full_vert[] = {
#include "full.vert.inc"
};

static const VkFormat formats[] = {[RGBA16F] = VK_FORMAT_R16G16B16A16_SFLOAT, [RGBA32F] = VK_FORMAT_R32G32B32A32_SFLOAT, [RGBA8] = VK_FORMAT_R8G8B8A8_UNORM};
static const VkShaderStageFlags STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

static const char *why_not_decoded(void) {
    const char *reason = stbi_failure_reason();
    return strcmp(reason, "too large") ? reason : "a side has more than 8192 pixels";
}

static bool can_be_decoded(struct picture *p) {
    int n;
    stbi_uc *pixels = stbi_load_from_memory(p->data, p->size, &p->w, &p->h, &n, 4);
    stbi_image_free(pixels);
    return pixels;
}

static size_t decoded_bytes(const struct shader_scene *s) {
    size_t bytes = 0;
    for (int i = 0; i < s->picture_count; i++) bytes += (size_t)s->picture[i].w * s->picture[i].h * 4;
    return bytes;
}

static bool read_picture(const struct shader_scene *s, struct picture *p, char *why_not, size_t size) {
    char path[PATH_MAX + 160];
    snprintf(path, sizeof path, "%s/%s", s->info.dir, p->file);
    struct stat st = {0};
    FILE *f = !stat(path, &st) && S_ISREG(st.st_mode) ? fopen(path, "rb") : NULL;
    if (f && st.st_size <= MAX_FILE_BYTES && (p->data = malloc(st.st_size + 1))) p->size = fread(p->data, 1, st.st_size, f);
    if (f) fclose(f);
    int n;
    if (st.st_size > MAX_FILE_BYTES) snprintf(why_not, size, "the image file is larger than %d MiB", MAX_FILE_BYTES >> 20);
    else if (!p->size) snprintf(why_not, size, "cannot read this image: no data");
    else if (stbi_info_from_memory(p->data, p->size, &p->w, &p->h, &n) && decoded_bytes(s) > MAX_DECODED_BYTES)
        snprintf(why_not, size, "the images of a scene can have at most %d MiB, with 4 bytes for each pixel, and this one with %dx%d pixels is too much",
                 MAX_DECODED_BYTES >> 20, p->w, p->h);
    else if (!can_be_decoded(p)) snprintf(why_not, size, "cannot read this image: %s", why_not_decoded());
    else return true;
    return false;
}

static bool load_picture(struct shader_scene *s, const struct channel *c, int *index, char *error, size_t size) {
    int i = 0;
    while (i < s->picture_count && strcmp(s->picture[i].file, c->file)) i++;
    struct picture *p = &s->picture[i];
    *index = i;
    if (i == s->picture_count) {
        if (i == MAX_PICTURES) { snprintf(error, size, "%s: more than %d images", s->info.id, MAX_PICTURES); return false; }
        char why_not[256];
        strcpy(p->file, c->file);
        s->picture_count++;
        if (!read_picture(s, p, why_not, sizeof why_not)) { snprintf(error, size, "%s/%s: %s", s->info.id, p->file, why_not); return false; }
    }
    p->mips |= c->filter == MIPMAP;
    return true;
}

static bool find_needed_images(struct shader_scene *s, char *error, size_t size) {
    const struct passes *all = &s->passes;
    for (int i = 0; i < all->count; i++)
        if (all->pass[i].target != SCREEN) {
            struct buffer *b = &s->buffer[all->pass[i].target];
            if (!b->used) b->first_pass = i;
            b->used = true;
            b->last_pass = i;
            s->has_still_passes |= all->pass[i].still;
        }
    for (int i = 0; i < all->count; i++)
        for (int k = 0; k < CHANNELS; k++) {
            const struct channel *c = &all->pass[i].channel[k];
            if (!s->reads[i][k]) continue;
            if (c->kind == NOTHING) s->needs_black = true;
            if (c->kind == PICTURE && !load_picture(s, c, &s->picture_of[i][k], error, size)) return false;
            if (c->kind != BUFFER) continue;
            struct buffer *b = &s->buffer[c->buffer];
            b->mips |= c->filter == MIPMAP;
            b->needs_previous_frame |= i <= b->last_pass;
            b->reads_itself |= i >= b->first_pass && i <= b->last_pass;
            s->alternates |= b->reads_itself;
        }
    return true;
}

static void create_layouts(struct shader_scene *s) {
    const VkDescriptorType FRAME = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, IMAGE = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding b[] = {{0, FRAME, 1, STAGES, NULL}, {1, IMAGE, 1, STAGES, NULL}, {2, IMAGE, 1, STAGES, NULL},
                                        {3, IMAGE, 1, STAGES, NULL}, {4, IMAGE, 1, STAGES, NULL}};
    VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1 + CHANNELS, .pBindings = b};
    VK(vkCreateDescriptorSetLayout(vk.dev, &li, NULL, &s->set_layout));
    VkPushConstantRange size = {STAGES, 0, sizeof(struct bm_pass)};
    VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &s->set_layout,
                                     .pushConstantRangeCount = 1, .pPushConstantRanges = &size};
    VK(vkCreatePipelineLayout(vk.dev, &pi, NULL, &s->layout));

    uint32_t count = s->passes.count * 2;
    VkDescriptorPoolSize ps[] = {{FRAME, count}, {IMAGE, count * CHANNELS}};
    VkDescriptorPoolCreateInfo di = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = count, .poolSizeCount = 2, .pPoolSizes = ps};
    VK(vkCreateDescriptorPool(vk.dev, &di, NULL, &s->pool));
    VkDescriptorSetLayout layouts[MAX_PASSES * 2];
    for (uint32_t i = 0; i < count; i++) layouts[i] = s->set_layout;
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = s->pool, .descriptorSetCount = count, .pSetLayouts = layouts};
    VK(vkAllocateDescriptorSets(vk.dev, &ai, *s->set));

    s->frames = vk_buffer(FRAME_STRIDE * MAX_IMAGES, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    s->frame_memory = vk_map(s->frames, (void **)&s->frame_data);
    VkDescriptorBufferInfo info = {s->frames, 0, offsetof(struct bm_frame_and_draws, draw)};
    for (uint32_t i = 0; i < count; i++) {
        VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->set[i / 2][i % 2], .dstBinding = 0, .descriptorCount = 1,
                                  .descriptorType = FRAME, .pBufferInfo = &info};
        vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
    }
    for (int i = 0; i < 6; i++) {
        VkFilter f = i / 2 == NEAREST ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        VkSamplerAddressMode mode = i % 2 == REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VkSamplerCreateInfo ci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = f, .minFilter = f, .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                                  .addressModeU = mode, .addressModeV = mode, .maxLod = i / 2 == MIPMAP ? VK_LOD_CLAMP_NONE : 0};
        VK(vkCreateSampler(vk.dev, &ci, NULL, &s->sampler_by_filter_and_wrap[i / 2][i % 2]));
    }
}

static bool create_pipelines(struct shader_scene *s, const struct shaders *code, char *error, size_t size) {
    static const VkPrimitiveTopology topologies[] = {[TRIANGLE_STRIP] = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, [TRIANGLES] = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        [LINES] = VK_PRIMITIVE_TOPOLOGY_LINE_LIST, [POINTS] = VK_PRIMITIVE_TOPOLOGY_POINT_LIST};
    static const VkCullModeFlags culls[] = {[CULL_NONE] = VK_CULL_MODE_NONE, [CULL_BACK] = VK_CULL_MODE_BACK_BIT, [CULL_FRONT] = VK_CULL_MODE_FRONT_BIT};
    const VkFrontFace front_in_picture_with_bottom_row_first = VK_FRONT_FACE_CLOCKWISE;
    static const VkBlendFactor blend[][2] = {[BLEND_ADD] = {VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE},
                                             [BLEND_ALPHA] = {VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA},
                                             [BLEND_OVER] = {VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA}};
    for (int i = 0; i < s->passes.count; i++) {
        const struct pass *p = &s->passes.pass[i];
        bool shapes = *p->vert_file;
        s->pipeline[i] = vk_pipeline(&(struct pipeline){
            .vert = shapes ? code->vert[i].code : full_vert, .vert_size = shapes ? code->vert[i].code_bytes : sizeof full_vert,
            .frag = code->frag[i].code, .frag_size = code->frag[i].code_bytes,
            .topology = shapes ? topologies[p->topology] : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cull = culls[p->cull], .front = p->target == SCREEN ? VK_FRONT_FACE_COUNTER_CLOCKWISE : front_in_picture_with_bottom_row_first,
            .blend_new = blend[p->blend][0], .blend_old = blend[p->blend][1],
            .format = p->target == SCREEN ? VK_FORMAT_B8G8R8A8_UNORM : formats[p->format], .layout = s->layout});
        if (!s->pipeline[i]) {
            snprintf(error, size, "%s/%s: the graphics driver does not accept this shader", s->info.id, p->frag_file);
            return false;
        }
    }
    return true;
}

struct scene *scene_open(const struct scene_info *info, char *error, size_t size) {
    struct shader_scene *s = calloc(1, sizeof *s);
    struct shaders code;
    s->info = *info;
    s->restart_frame_number = true;
    if (!scene_passes(info, &s->passes, error, size) || !compile_shaders(info, &s->passes, false, &code, error, size)) {
        free(s);
        return NULL;
    }
    for (int i = 0; i < s->passes.count; i++)
        for (int k = 0; k < CHANNELS; k++) s->reads[i][k] = code.vert[i].reads_channel[k] || code.frag[i].reads_channel[k];
    create_layouts(s);
    bool ok = find_needed_images(s, error, size) && create_pipelines(s, &code, error, size);
    free_shaders(&code);
    for (int i = 0; i < BUFFERS; i++) s->scene.needs_previous_frames |= s->buffer[i].needs_previous_frame;
    if (ok) return &s->scene;
    scene_close(&s->scene);
    return NULL;
}

void scene_configure(struct scene *scene, const struct scene_info *info) {
    ((struct shader_scene *)scene)->info = *info;
    scene->still_passes_are_old = true;
}

static uint32_t levels(uint32_t w, uint32_t h) {
    uint32_t n = 1;
    while (w >> n || h >> n) n++;
    return n;
}

static uint32_t scaled(uint32_t size, float scale) {
    uint32_t n = lroundf(size * scale);
    return n ? n : 1;
}

static void barrier(VkCommandBuffer c, VkImage image, uint32_t level, uint32_t count, VkImageLayout from, VkImageLayout to) {
    const VkPipelineStageFlags2 all = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkImageMemoryBarrier2 b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, NULL, all, VK_ACCESS_2_MEMORY_WRITE_BIT, all,
                               VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
                               image, {VK_IMAGE_ASPECT_COLOR_BIT, level, count, 0, 1}};
    VkDependencyInfo d = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &b};
    vkCmdPipelineBarrier2(c, &d);
}

static void fill_smaller_levels(VkCommandBuffer c, const struct image *im, VkImageLayout layout_of_largest) {
    const VkImageLayout SRC = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, DST = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    for (uint32_t l = 0; l < im->levels; l++) {
        if (l) {
            VkImageBlit blit = {{VK_IMAGE_ASPECT_COLOR_BIT, l - 1, 0, 1}, {{0}, {im->w >> (l - 1) ?: 1, im->h >> (l - 1) ?: 1, 1}},
                                {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, {{0}, {im->w >> l ?: 1, im->h >> l ?: 1, 1}}};
            barrier(c, im->image, l, 1, VK_IMAGE_LAYOUT_UNDEFINED, DST);
            vkCmdBlitImage(c, im->image, SRC, im->image, DST, 1, &blit, VK_FILTER_LINEAR);
        }
        barrier(c, im->image, l, 1, l ? DST : layout_of_largest, SRC);
    }
    barrier(c, im->image, 0, im->levels, SRC, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static void upload_picture(const struct picture *p) {
    int w, h, n;
    void *to;
    stbi_set_flip_vertically_on_load_thread(1);
    stbi_uc *pixels = stbi_load_from_memory(p->data, p->size, &w, &h, &n, 4);
    if (!pixels) die("out of memory");
    size_t size = (size_t)w * h * 4;
    VkBuffer staging = vk_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    VkDeviceMemory memory = vk_map(staging, &to);
    memcpy(to, pixels, size);
    stbi_image_free(pixels);
    VkCommandBuffer c = vk_begin_once();
    barrier(c, p->image.image, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {w, h, 1}};
    vkCmdCopyBufferToImage(c, staging, p->image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    fill_smaller_levels(c, &p->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vk_end_once(c);
    vkDestroyBuffer(vk.dev, staging, NULL);
    vkFreeMemory(vk.dev, memory, NULL);
}

static void clear_image(VkCommandBuffer c, const struct image *im) {
    vk_barrier(c, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_begin_rendering_on_black(c, im);
    vkCmdEndRendering(c);
}

static int list_images(struct shader_scene *s, bool kept, struct image **list) {
    int n = 0;
    for (int i = 0; i < BUFFERS; i++)
        for (int k = 0; s->buffer[i].used && s->buffer[i].needs_previous_frame == kept && k <= s->buffer[i].reads_itself; k++) list[n++] = &s->buffer[i].image[k];
    for (int i = 0; !kept && i < s->picture_count; i++) list[n++] = &s->picture[i].image;
    if (!kept && s->needs_black) list[n++] = &s->black;
    return n;
}

static bool allocate(struct shader_scene *s, bool kept, VkDeviceMemory *memory) {
    struct image *list[MAX_LIST], images[MAX_LIST];
    int n = list_images(s, kept, list);
    if (!n) return true;
    for (int i = 0; i < n; i++) images[i] = *list[i];
    if (!vk_try_allocate(images, n, memory)) return false;
    for (int i = 0; i < n; i++) *list[i] = images[i];
    return true;
}

static void release(struct shader_scene *s, bool kept, VkDeviceMemory *memory) {
    struct image *list[MAX_LIST];
    int n = *memory ? list_images(s, kept, list) : 0;
    for (int i = 0; i < n; i++) vk_destroy_images(list[i], 1);
    for (int i = 0; *memory && i < BUFFERS; i++)
        for (int k = 0; s->buffer[i].needs_previous_frame == kept && k < 2; k++) {
            vkDestroyImageView(vk.dev, s->buffer[i].view_of_largest_level[k], NULL);
            s->buffer[i].view_of_largest_level[k] = NULL;
        }
    vkFreeMemory(vk.dev, *memory, NULL);
    *memory = NULL;
}

static VkImageView view_of_largest_level(const struct image *im) {
    VkImageViewCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im->image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                .format = im->format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkImageView view;
    VK(vkCreateImageView(vk.dev, &ci, NULL, &view));
    return view;
}

static struct image image_to_draw(const struct buffer *b, int k) {
    struct image im = b->image[k];
    if (b->mips) im.view = b->view_of_largest_level[k];
    return im;
}

static bool create_images(struct shader_scene *s, uint32_t w, uint32_t h) {
    const VkImageUsageFlags copies = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    bool new_kept = !s->kept_memory || s->kept_for_w != w || s->kept_for_h != h;
    if (new_kept) release(s, true, &s->kept_memory);
    for (int i = 0; i < BUFFERS; i++) {
        struct buffer *b = &s->buffer[i];
        if (!b->used || (b->needs_previous_frame && !new_kept)) continue;
        const struct pass *p = &s->passes.pass[b->first_pass];
        uint32_t bw = scaled(w, p->scale), bh = scaled(h, p->scale);
        for (int k = 0; k <= b->reads_itself; k++)
            b->image[k] = (struct image){formats[p->format], bw, bh, b->mips ? levels(bw, bh) : 1,
                                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (b->mips ? copies : 0), NULL, NULL};
    }
    for (int i = 0; i < s->picture_count; i++) {
        struct picture *p = &s->picture[i];
        p->image = (struct image){VK_FORMAT_R8G8B8A8_UNORM, p->w, p->h, p->mips ? levels(p->w, p->h) : 1, VK_IMAGE_USAGE_SAMPLED_BIT | copies, NULL, NULL};
    }
    s->black = (struct image){VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, NULL, NULL};
    if (new_kept && !allocate(s, true, &s->kept_memory)) return false;
    if (!allocate(s, false, &s->memory)) {
        if (new_kept) release(s, true, &s->kept_memory);
        return false;
    }
    for (int i = 0; i < BUFFERS; i++) {
        struct buffer *b = &s->buffer[i];
        for (int k = 0; b->used && b->mips && !b->view_of_largest_level[k] && k <= b->reads_itself; k++) b->view_of_largest_level[k] = view_of_largest_level(&b->image[k]);
    }

    for (int i = 0; i < s->picture_count; i++) upload_picture(&s->picture[i]);
    if (!s->needs_black && !(new_kept && s->kept_memory)) return true;
    VkCommandBuffer c = vk_begin_once();
    if (s->needs_black) {
        clear_image(c, &s->black);
        vk_barrier(c, s->black.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    for (int i = 0; new_kept && i < BUFFERS; i++) {
        struct buffer *b = &s->buffer[i];
        for (int k = 0; b->used && b->needs_previous_frame && k <= b->reads_itself; k++) {
            struct image im = image_to_draw(b, k);
            clear_image(c, &im);
            if (b->mips) fill_smaller_levels(c, &im, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            else vk_barrier(c, im.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    }
    vk_end_once(c);
    if (new_kept && s->kept_memory) {
        s->restart_frame_number = true;
        s->kept_for_w = w;
        s->kept_for_h = h;
    }
    return true;
}

static const struct image *image_to_read(const struct shader_scene *s, int pass, int channel, int variant) {
    const struct channel *c = &s->passes.pass[pass].channel[channel];
    if (c->kind == PICTURE) return &s->picture[s->picture_of[pass][channel]].image;
    if (c->kind == NOTHING) return &s->black;
    const struct buffer *b = &s->buffer[c->buffer];
    if (!b->reads_itself) return &b->image[0];
    return &b->image[pass > b->last_pass ? variant : !variant];
}

static void write_sets(struct shader_scene *s) {
    for (int i = 0; i < s->passes.count; i++)
        for (int k = 0; k < CHANNELS; k++) {
            const struct channel *c = &s->passes.pass[i].channel[k];
            for (int v = 0; v < 2 && s->reads[i][k]; v++) {
                VkDescriptorImageInfo info = {s->sampler_by_filter_and_wrap[c->filter][c->wrap], image_to_read(s, i, k, v)->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = s->set[i][v], .dstBinding = 1 + k, .descriptorCount = 1,
                                          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &info};
                vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
            }
        }
}

static int recording_of(int variant, bool with_still_passes) { return variant + (with_still_passes ? 0 : 2); }

static void record(struct shader_scene *s, struct output *o, uint32_t image, int variant, bool with_still_passes) {
    o->variant = recording_of(variant, with_still_passes);
    VkCommandBuffer c = vk_begin(o, image);
    for (int i = 0; i < s->passes.count; i++) {
        const struct pass *p = &s->passes.pass[i];
        if (p->still && !with_still_passes) continue;
        const struct buffer *b = p->target == SCREEN ? NULL : &s->buffer[p->target];
        struct image to = b ? image_to_draw(b, b->reads_itself ? variant : 0) : o->image[image];
        if (!i || p[-1].target != p->target) {
            vk_label(c, p->frag_file);
            vk_barrier(c, to.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            vk_begin_rendering_on_black(c, &to);
        }
        VkViewport bottom_row_first = {0, 0, to.w, to.h, 0, 1}, top_row_first = {0, to.h, to.w, -(float)to.h, 0, 1};
        vkCmdSetViewport(c, 0, 1, b ? &bottom_row_first : &top_row_first);
        struct bm_pass k = {{to.w, to.h, 1}, .mark_loops = s->info.mark_loops};
        for (int n = 0; n < CHANNELS; n++)
            if (s->reads[i][n]) {
                const struct image *from = image_to_read(s, i, n, variant);
                memcpy(k.channel_resolution[n], (float[]){from->w, from->h, 1}, 12);
            }
        vkCmdPushConstants(c, s->layout, STAGES, 0, sizeof k, &k);
        vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, s->layout, 0, 1, &s->set[i][variant], 1, &(uint32_t){image * FRAME_STRIDE});
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, s->pipeline[i]);
        if (*p->vert_file) vkCmdDrawIndirect(c, s->frames, image * FRAME_STRIDE + offsetof(struct bm_frame_and_draws, draw[i]), 1, 0);
        else vkCmdDraw(c, 3, 1, 0, 0);
        if (i + 1 < s->passes.count && p[1].target == p->target) continue;
        vkCmdEndRendering(c);
        if (b && b->mips) fill_smaller_levels(c, &to, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        else if (b) vk_barrier(c, to.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vk_label(c, NULL);
    }
    vk_end(o, image);
}

void scene_start(struct scene *scene, struct output *o) {
    struct shader_scene *s = (struct shader_scene *)scene;
    s->out = o;
    s->scene.out_of_memory = !create_images(s, o->image[0].w, o->image[0].h);
    if (s->scene.out_of_memory) return;
    write_sets(s);
    for (uint32_t i = 0; i < o->count; i++)
        for (int v = 0; v <= s->alternates; v++) {
            record(s, o, i, v, true);
            if (s->has_still_passes) record(s, o, i, v, false);
        }
    s->scene.still_passes_are_old = true;
}

void scene_stop(struct scene *scene) {
    struct shader_scene *s = (struct shader_scene *)scene;
    release(s, false, &s->memory);
}

static float mixed_value(const struct param *p, int k, double light) {
    if (!p->has_light_value) return p->value[k];
    if (p->type == PARAM_INT || p->type == PARAM_BOOL) light = light >= 0.5;
    return p->value[k] * (1 - light) + p->light_value[k] * light;
}

void scene_draw(struct scene *scene, uint32_t image, const struct moment *m) {
    struct shader_scene *s = (struct shader_scene *)scene;
    if (s->restart_frame_number) s->first_frame = m->frame;
    s->restart_frame_number = false;
    if (s->alternates) s->variant = !s->variant;
    bool with_still_passes = !s->has_still_passes || scene->still_passes_are_old || m->light != s->light_of_still_passes;
    s->out->variant = recording_of(s->variant, with_still_passes);
    scene->still_passes_are_old = false;
    s->light_of_still_passes = m->light;

    struct timespec t;
    struct tm d;
    clock_gettime(CLOCK_REALTIME, &t);
    localtime_r(&t.tv_sec, &d);
    int month_from_zero = d.tm_mon;
    struct bm_frame_and_draws f = {{d.tm_year + 1900, month_from_zero, d.tm_mday, d.tm_hour * 3600 + d.tm_min * 60 + d.tm_sec + t.tv_nsec * 1e-9f},
                      .time = fmod(m->seconds, s->info.loop), .step = m->step, .rate = m->fps, .number = m->frame - s->first_frame, .light = m->light};
    for (int i = 0; i < s->info.param_count; i++) {
        const struct param *p = &s->info.params[i];
        for (int k = 0; k < 3; k++)
            if (p->type == PARAM_INT || p->type == PARAM_BOOL) f.params[i][k].i = mixed_value(p, k, m->light);
            else f.params[i][k].f = mixed_value(p, k, m->light);
    }
    for (int i = 0; i < s->passes.count; i++) {
        const struct pass *p = &s->passes.pass[i];
        uint32_t instances = p->instances_param < 0 ? p->instances : mixed_value(&s->info.params[p->instances_param], 0, m->light);
        bool draws = p->target != SCREEN || !m->only_buffers;
        f.draw[i] = (VkDrawIndirectCommand){p->vertices, draws ? instances : 0, 0, 0};
    }
    memcpy(s->frame_data + image * FRAME_STRIDE, &f, sizeof f);
}

void scene_close(struct scene *scene) {
    struct shader_scene *s = (struct shader_scene *)scene;
    release(s, true, &s->kept_memory);
    for (int i = 0; i < s->passes.count; i++) vkDestroyPipeline(vk.dev, s->pipeline[i], NULL);
    vkDestroyPipelineLayout(vk.dev, s->layout, NULL);
    vkDestroyDescriptorPool(vk.dev, s->pool, NULL);
    vkDestroyDescriptorSetLayout(vk.dev, s->set_layout, NULL);
    for (int i = 0; i < 6; i++) vkDestroySampler(vk.dev, s->sampler_by_filter_and_wrap[i / 2][i % 2], NULL);
    vkDestroyBuffer(vk.dev, s->frames, NULL);
    vkFreeMemory(vk.dev, s->frame_memory, NULL);
    for (int i = 0; i < s->picture_count; i++) free(s->picture[i].data);
    free(s);
}
