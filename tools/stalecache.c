// Pixel shaders must never see old texture data. The same image memory gets new contents again and again, and a pixel shader reads it after each write.
// usage: stalecache <driver .so | libvulkan.so> [first round number, 1]
// SECS=15: repeat all cases until this many seconds are over. All cases run at least once.
// CONTROL=1: compute shaders read instead of pixel shaders, first with the right barrier, then with one that leaves out the shader read. The second
//   part is wrong on purpose. It shows whether old texels can be seen on this GPU at all. It never prints OK: exit code 3, or 1 if the right barrier fails.
// Writers: render pass, compute shader, copy from a buffer, clear command, processor (linear image or buffer, between two submissions).
// Readers: texelFetch, nearest sampler, uniform texel buffer. Images: plain, second mip level, second array layer. 16, 256 and 1024 squared. R32_UINT and RGBA8.
// One round: read the old contents (so that the caches hold them), write the new ones, barrier, read again. Both results are checked, every pixel.
// These three steps are in one command buffer, in separate ones of one submission, or in separate submissions.
// 1024 squared: one format and one kind of image per writer in each turn, the next turn takes others. After six turns all were there.
// Compile with -O2. The time of each writer is printed for the first turn: all of it, waiting for the GPU, checking the results.
// The value depends on the round and the texel. Only the clear command gives all texels the same value in a round.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include "shaders/stalecache.inc"
static const uint32_t full_vs[] =
#include "shaders/passts_vs.inc"
;
enum { ROUNDS = 3, SHOTS = ROUNDS * 2, MAXSIDE = 1024, MAX_CMDS = ROUNDS * 3 + 2, MAX_SHOWN = 10 };
enum { PASS, COMPUTE, COPY, CLEAR, HOST, WRITERS };
enum { FETCH, SAMPLER, TEXELS, READERS };
enum { PLAIN, MIP, LAYER, KINDS };
enum { ONE_CMD, MANY_CMDS, MANY_SUBMITS, MODES };
static const char *writer_name[] = {"render pass", "compute", "copy", "clear", "processor"}, *reader_name[] = {"texelFetch", "sampler", "texel buffer"};
static const char *kind_name[] = {"plain", "mip level 1", "array layer 1"}, *mode_name[] = {"one command buffer", "separate command buffers", "separate submissions"};
static const char *format_name[] = {"R32_UINT", "RGBA8"};
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define FN(n) static PFN_##n n
FN(vkGetDeviceQueue); FN(vkCreateImage); FN(vkDestroyImage); FN(vkGetImageMemoryRequirements); FN(vkAllocateMemory); FN(vkFreeMemory); FN(vkBindImageMemory);
FN(vkCreateImageView); FN(vkDestroyImageView); FN(vkCreateBuffer); FN(vkDestroyBuffer); FN(vkGetBufferMemoryRequirements); FN(vkBindBufferMemory); FN(vkCreateBufferView);
FN(vkDestroyBufferView); FN(vkMapMemory); FN(vkInvalidateMappedMemoryRanges); FN(vkCreateSampler); FN(vkCreateShaderModule); FN(vkCreateDescriptorSetLayout); FN(vkCreateDescriptorPool);
FN(vkAllocateDescriptorSets); FN(vkUpdateDescriptorSets); FN(vkCreatePipelineLayout); FN(vkCreateGraphicsPipelines); FN(vkCreateComputePipelines);
FN(vkCreateCommandPool); FN(vkResetCommandPool); FN(vkAllocateCommandBuffers); FN(vkBeginCommandBuffer); FN(vkEndCommandBuffer); FN(vkQueueSubmit); FN(vkQueueWaitIdle);
FN(vkGetImageSubresourceLayout); FN(vkCmdPipelineBarrier2); FN(vkCmdBeginRendering); FN(vkCmdEndRendering); FN(vkCmdBindPipeline); FN(vkCmdBindDescriptorSets);
FN(vkCmdPushConstants); FN(vkCmdSetViewport); FN(vkCmdSetScissor); FN(vkCmdDraw); FN(vkCmdDispatch); FN(vkCmdCopyBuffer); FN(vkCmdCopyBufferToImage);
FN(vkCmdCopyImageToBuffer); FN(vkCmdClearColorImage); FN(vkCmdFillBuffer);
static VkDevice d; static VkQueue q; static VkPhysicalDeviceMemoryProperties mp; static VkPipelineLayout pl; static VkDescriptorSet set;
static VkCommandPool cp; static VkCommandBuffer cb[MAX_CMDS]; static int used, sent;
static const VkFormat formats[2] = {VK_FORMAT_R32_UINT, VK_FORMAT_R8G8B8A8_UNORM};
static const VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
typedef struct { VkBuffer b; VkDeviceMemory m; uint32_t *map; } Buf;
typedef struct { VkImage i; VkImageView v; VkDeviceMemory m; uint8_t *map; VkSubresourceLayout at; VkImageSubresourceRange range; VkImageLayout layout; } Img;
typedef struct { uint32_t seq, size, first; } Push;
static uint32_t seq; static uint64_t texels, old, other; static int shown, back_coherent = 1; static double waited, checked;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static uint32_t word(uint32_t x, uint32_t y, uint32_t s) { return x * 73856093u ^ y * 19349663u ^ s * 83492791u; } // the same in stalecache_write.glsl
// Memory type with all of "want", if possible also with "nice"
static uint32_t memtype(uint32_t bits, uint32_t want, uint32_t nice) {
  for (int pass = 0; pass < 2; pass++, nice = 0) for (uint32_t t = 0; t < mp.memoryTypeCount; t++)
    if ((bits >> t & 1) && (mp.memoryTypes[t].propertyFlags & (want | nice)) == (want | nice)) return t;
  printf("no memory type with flags %#x\nFAIL\n", want); _exit(1);
}
enum { VISIBLE = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, CACHED = VK_MEMORY_PROPERTY_HOST_CACHED_BIT, LOCAL = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT };
// The best memory to read results from: cached and coherent, only cached, only coherent
static uint32_t cached_flags(VkDeviceSize size, VkBufferUsageFlags usage) {
  static const uint32_t tries[2] = {VISIBLE | CACHED, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | CACHED};
  VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage}; VkMemoryRequirements mr; VkBuffer b;
  CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr); vkDestroyBuffer(d, b, 0);
  for (int i = 0; i < 2; i++) for (uint32_t t = 0; t < mp.memoryTypeCount; t++) if ((mr.memoryTypeBits >> t & 1) && (mp.memoryTypes[t].propertyFlags & tries[i]) == tries[i]) return tries[i];
  return VISIBLE;
}
static Buf make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, uint32_t want, uint32_t nice) {
  Buf r = {0}; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage}; VkMemoryRequirements mr;
  CHECK(vkCreateBuffer(d, &bc, 0, &r.b)); vkGetBufferMemoryRequirements(d, r.b, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = memtype(mr.memoryTypeBits, want, nice)};
  CHECK(vkAllocateMemory(d, &ma, 0, &r.m)); CHECK(vkBindBufferMemory(d, r.b, r.m, 0));
  if (want & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) CHECK(vkMapMemory(d, r.m, 0, VK_WHOLE_SIZE, 0, (void **)&r.map));
  return r;
}
// An image whose level or layer in use has "side" squared texels
static Img make_image(VkFormat format, VkImageUsageFlags usage, uint32_t side, int kind, int linear) {
  Img r = {.layout = linear ? VK_IMAGE_LAYOUT_PREINITIALIZED : VK_IMAGE_LAYOUT_UNDEFINED}; const uint32_t mip = kind == MIP, layer = kind == LAYER; r.range = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, layer, 1};
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = format, .extent = {side << mip, side << mip, 1}, .mipLevels = 1 + mip, .arrayLayers = 1 + layer, .samples = 1,
    .tiling = linear ? VK_IMAGE_TILING_LINEAR : VK_IMAGE_TILING_OPTIMAL, .usage = usage, .initialLayout = r.layout};
  VkMemoryRequirements mr; CHECK(vkCreateImage(d, &ci, 0, &r.i)); vkGetImageMemoryRequirements(d, r.i, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = memtype(mr.memoryTypeBits, linear ? VISIBLE : 0, linear ? 0 : LOCAL)};
  CHECK(vkAllocateMemory(d, &ma, 0, &r.m)); CHECK(vkBindImageMemory(d, r.i, r.m, 0));
  if (linear) {
    VkImageSubresource is = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0}; vkGetImageSubresourceLayout(d, r.i, &is, &r.at);
    CHECK(vkMapMemory(d, r.m, 0, VK_WHOLE_SIZE, 0, (void **)&r.map));
  }
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = r.i, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = r.range};
  CHECK(vkCreateImageView(d, &vi, 0, &r.v)); return r;
}
static void free_buffer(Buf *b) { vkDestroyBuffer(d, b->b, 0); vkFreeMemory(d, b->m, 0); }
static void free_image(Img *i) { vkDestroyImageView(d, i->v, 0); vkDestroyImage(d, i->i, 0); vkFreeMemory(d, i->m, 0); }
static VkPipelineShaderStageCreateInfo stage(VkShaderStageFlagBits s, const uint32_t *code, size_t size) {
  VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code}; VkShaderModule m; CHECK(vkCreateShaderModule(d, &si, 0, &m));
  return (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = s, .module = m, .pName = "main"};
}
static VkPipeline compute(const uint32_t *code, size_t size) {
  VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = stage(VK_SHADER_STAGE_COMPUTE_BIT, code, size), .layout = pl}; VkPipeline p; CHECK(vkCreateComputePipelines(d, 0, 1, &ci, 0, &p)); return p;
}
// A full screen triangle. Without a format there is no attachment and the shader writes a buffer.
static VkPipeline pixel(const uint32_t *code, size_t size, VkFormat format) {
  const uint32_t targets = format != VK_FORMAT_UNDEFINED;
  VkPipelineShaderStageCreateInfo ss[2] = {stage(VK_SHADER_STAGE_VERTEX_BIT, full_vs, sizeof full_vs), stage(VK_SHADER_STAGE_FRAGMENT_BIT, code, size)};
  VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .cullMode = VK_CULL_MODE_NONE, .lineWidth = 1};
  VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = targets, .pAttachments = &at};
  VkDynamicState dy[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dy};
  VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = targets, .pColorAttachmentFormats = &format};
  VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt,
    .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .pDynamicState = &ds, .layout = pl};
  VkPipeline p; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &p)); return p;
}

static void begin(void) { VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; CHECK(vkBeginCommandBuffer(cb[used], &bi)); }
static void start(void) { CHECK(vkResetCommandPool(d, cp, 0)); used = sent = 0; begin(); } // only when the GPU is idle
static void submit(void) { // everything recorded so far, the next command buffer is not begun
  CHECK(vkEndCommandBuffer(cb[used])); used++;
  VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = used - sent, .pCommandBuffers = cb + sent}; CHECK(vkQueueSubmit(q, 1, &si, 0)); sent = used;
}
static void cut(int mode) { // between two steps
  if (mode == ONE_CMD) return;
  if (mode == MANY_CMDS) { CHECK(vkEndCommandBuffer(cb[used])); used++; } else submit();
  begin();
}
static void draw(VkPipeline p, VkImageView target, Push push) {
  VkCommandBuffer c = cb[used]; const float s = push.size; VkRect2D area = {{0, 0}, {push.size, push.size}}; VkViewport vp = {0, 0, s, s, 0, 1};
  VkRenderingAttachmentInfo at = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = target, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
  VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area, .layerCount = 1, .colorAttachmentCount = target != VK_NULL_HANDLE, .pColorAttachments = &at};
  vkCmdBeginRendering(c, &ri); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, p); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &set, 0, 0);
  vkCmdPushConstants(c, pl, stages, 0, sizeof push, &push); vkCmdSetViewport(c, 0, 1, &vp); vkCmdSetScissor(c, 0, 1, &area); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndRendering(c);
}
static void dispatch(VkPipeline p, Push push) {
  VkCommandBuffer c = cb[used]; vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, p); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &set, 0, 0);
  vkCmdPushConstants(c, pl, stages, 0, sizeof push, &push); vkCmdDispatch(c, push.size / 8, push.size / 8, 1);
}

typedef struct { int writer, reader, kind, format, mode; uint32_t side; Img *img; Buf *buf; } Case; // either img or buf
static Buf upload, back; static Img shot[3][SHOTS]; static const uint32_t sides[3] = {16, 256, MAXSIDE};
static VkPipeline p_write[3], c_write[3], p_read[2][READERS], c_read[2][READERS];

static void barrier(const Case *k, VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da, VkImageLayout from) {
  VkImageMemoryBarrier2 ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = ss, .srcAccessMask = sa, .dstStageMask = ds, .dstAccessMask = da, .oldLayout = from, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED};
  VkBufferMemoryBarrier2 bb = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, .srcStageMask = ss, .srcAccessMask = sa, .dstStageMask = ds, .dstAccessMask = da,
    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .size = VK_WHOLE_SIZE};
  VkDependencyInfo di = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .pImageMemoryBarriers = &ib, .pBufferMemoryBarriers = &bb};
  if (k->img) { ib.image = k->img->i; ib.subresourceRange = k->img->range; di.imageMemoryBarrierCount = 1; } else { bb.buffer = k->buf->b; di.bufferMemoryBarrierCount = 1; }
  vkCmdPipelineBarrier2(cb[used], &di);
}
static void wait_idle(void) { const double t = now(); CHECK(vkQueueWaitIdle(q)); waited += now() - t; }
static uint32_t expected(const Case *k, uint32_t x, uint32_t y, uint32_t s) { return k->writer == CLEAR ? word(0, 0, s) : word(x, y, s); }
static void make_row(const Case *k, uint32_t *row, uint32_t y, uint32_t s) {
  if (k->writer == CLEAR) { const uint32_t w = word(0, 0, s); for (uint32_t x = 0; x < k->side; x++) row[x] = w; return; }
  const uint32_t rest = word(0, y, s); for (uint32_t x = 0; x < k->side; x++) row[x] = x * 73856093u ^ rest;
}
// By the processor, for the copy and for its own images. The GPU must not use the memory.
static void fill(const Case *k, uint8_t *to, size_t pitch, uint32_t s) {
  uint32_t row[MAXSIDE]; for (uint32_t y = 0; y < k->side; y++) { make_row(k, row, y, s); memcpy(to + y * pitch, row, k->side * 4); }
}
static void host_write(const Case *k, uint32_t s) {
  if (k->img) fill(k, k->img->map + k->img->at.offset, k->img->at.rowPitch, s); else fill(k, (uint8_t *)k->buf->map, k->side * 4, s);
}
static void write_stage(const Case *k, VkPipelineStageFlags2 *stage, VkAccessFlags2 *access) {
  switch (k->writer) {
  case PASS: *stage = k->img ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; *access = k->img ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT; break;
  case COMPUTE: *stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT; *access = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT; break;
  case COPY: *stage = VK_PIPELINE_STAGE_2_COPY_BIT; *access = VK_ACCESS_2_TRANSFER_WRITE_BIT; break;
  default: *stage = k->img ? VK_PIPELINE_STAGE_2_CLEAR_BIT : VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; *access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  }
}
// "slot" is the place in the upload buffer, which fill() has already written.
static void gpu_write(const Case *k, uint32_t s, int slot) {
  VkCommandBuffer c = cb[used]; const uint32_t n = k->side * k->side * 4; const Push push = {s, k->side, 0}; const int to = k->img ? k->format : 2;
  if (k->writer == PASS) draw(p_write[to], k->img ? k->img->v : VK_NULL_HANDLE, push);
  else if (k->writer == COMPUTE) dispatch(c_write[to], push);
  else if (k->writer == COPY && k->img) {
    VkBufferImageCopy r = {.bufferOffset = (VkDeviceSize)slot * n, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, k->img->range.baseMipLevel, k->img->range.baseArrayLayer, 1}, .imageExtent = {k->side, k->side, 1}};
    vkCmdCopyBufferToImage(c, upload.b, k->img->i, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
  } else if (k->writer == COPY) { VkBufferCopy r = {(VkDeviceSize)slot * n, 0, n}; vkCmdCopyBuffer(c, upload.b, k->buf->b, 1, &r); }
  else if (k->img) {
    const uint32_t w = word(0, 0, s); VkClearColorValue v = {.uint32 = {w}}; if (k->format) for (int i = 0; i < 4; i++) v.float32[i] = (w >> i * 8 & 255) / 255.0f;
    vkCmdClearColorImage(c, k->img->i, VK_IMAGE_LAYOUT_GENERAL, &v, 1, &k->img->range);
  } else vkCmdFillBuffer(c, k->buf->b, 0, n, word(0, 0, s));
}
static void read_back(const Case *k, int size, int control, int shot_nr) {
  const Push push = {0, k->side, shot_nr * k->side * k->side};
  if (control) dispatch(c_read[k->format][k->reader], push); else draw(p_read[k->format][k->reader], shot[size][shot_nr].v, push);
}
static void compare(const Case *k, const uint32_t *got, uint32_t s, const char *when) {
  uint32_t have[MAXSIDE], row[MAXSIDE]; // the mapped memory is slow to read if the processor does not cache it, so read each row once and in one go
  for (uint32_t y = 0; y < k->side; y++) {
   memcpy(have, got + y * k->side, k->side * 4); make_row(k, row, y, s); if (!memcmp(have, row, k->side * 4)) continue;
   for (uint32_t x = 0; x < k->side; x++) {
    const uint32_t g = have[x], want = row[x]; if (g == want) continue;
    uint32_t ago = 1; while (ago <= 8 && g != expected(k, x, y, s - ago)) ago++;
    if (ago <= 8) old++; else other++;
    if (shown++ < MAX_SHOWN) {
      printf("  %s, %s, %s, %s, %u squared, %s, %s: texel %u,%u of round %u is %08x instead of %08x", writer_name[k->writer], reader_name[k->reader], k->img ? kind_name[k->kind] : "buffer", format_name[k->format], k->side, mode_name[k->mode], when, x, y, s, g, want);
      if (ago <= 8) printf(", the value of %u round%s before\n", ago, ago > 1 ? "s" : ""); else puts("");
    }
   }
  }
  texels += (uint64_t)k->side * k->side;
}
// control: 0 pixel shaders read, 1 compute shaders read, 2 compute shaders read and the barrier leaves out the shader read
static void run(const Case *k, int size, int control) {
  const VkPipelineStageFlags2 rs = control ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; const VkAccessFlags2 ra = control == 2 ? 0 : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  const uint32_t n = k->side * k->side, first = seq; VkPipelineStageFlags2 ws = 0; VkAccessFlags2 wa = 0; if (k->writer != HOST) write_stage(k, &ws, &wa);
  // Contents of round "first". The barrier here is always complete.
  if (k->writer == COPY) for (int r = 0; r <= ROUNDS; r++) fill(k, (uint8_t *)upload.map + (size_t)r * n * 4, k->side * 4, first + r);
  start();
  if (k->writer == HOST) { host_write(k, first); if (k->img) barrier(k, VK_PIPELINE_STAGE_2_NONE, 0, rs, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, k->img->layout), k->img->layout = VK_IMAGE_LAYOUT_GENERAL; }
  else {
    // The old contents may go, the GPU is idle.
    if (k->img) barrier(k, VK_PIPELINE_STAGE_2_NONE, 0, ws, wa, VK_IMAGE_LAYOUT_UNDEFINED);
    gpu_write(k, first, 0); barrier(k, ws, wa, rs, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_GENERAL);
  }
  submit(); wait_idle(); start();
  for (int r = 0; r < ROUNDS; r++) {
    read_back(k, size, control, r * 2);
    if (k->writer == HOST) { // a submission makes what the processor wrote before visible, no barrier needed
      submit(); wait_idle(); host_write(k, first + r + 1); begin();
    } else {
      cut(k->mode); barrier(k, rs, 0, ws, wa, VK_IMAGE_LAYOUT_GENERAL); gpu_write(k, first + r + 1, r + 1);
      cut(k->mode); barrier(k, ws, wa, rs, ra, VK_IMAGE_LAYOUT_GENERAL);
    }
    read_back(k, size, control, r * 2 + 1);
    if (k->writer == HOST) { submit(); wait_idle(); begin(); } else cut(k->mode);
  }
  VkBufferMemoryBarrier2 bb = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, .srcStageMask = control ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_2_COPY_BIT, .srcAccessMask = control ? VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT : VK_ACCESS_2_TRANSFER_WRITE_BIT,
    .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT, .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .buffer = back.b, .size = VK_WHOLE_SIZE};
  if (!control) {
    VkImageMemoryBarrier2 ib[SHOTS];
    for (int i = 0; i < SHOTS; i++) ib[i] = (VkImageMemoryBarrier2){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, .srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = shot[size][i].i, .subresourceRange = shot[size][i].range};
    VkDependencyInfo di = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = SHOTS, .pImageMemoryBarriers = ib}; vkCmdPipelineBarrier2(cb[used], &di);
    for (int i = 0; i < SHOTS; i++) {
      VkBufferImageCopy r = {.bufferOffset = (VkDeviceSize)i * n * 4, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {k->side, k->side, 1}};
      vkCmdCopyImageToBuffer(cb[used], shot[size][i].i, VK_IMAGE_LAYOUT_GENERAL, back.b, 1, &r);
    }
  }
  VkDependencyInfo di = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .bufferMemoryBarrierCount = 1, .pBufferMemoryBarriers = &bb}; vkCmdPipelineBarrier2(cb[used], &di);
  submit(); wait_idle();
  const double t = now();
  if (!back_coherent) { VkMappedMemoryRange mr = {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, .memory = back.m, .size = VK_WHOLE_SIZE}; CHECK(vkInvalidateMappedMemoryRanges(d, 1, &mr)); }
  for (int r = 0; r < ROUNDS; r++) { compare(k, back.map + (size_t)r * 2 * n, first + r, "before the write"); compare(k, back.map + (size_t)(r * 2 + 1) * n, first + r + 1, "after the write"); }
  checked += now() - t; seq += ROUNDS + 9; // so that values of the case before do not look like old ones of this case
}

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  if (c < 2) { puts("usage: stalecache <driver .so | libvulkan.so> [first round number]\nFAIL"); return 2; }
  const int control = getenv("CONTROL") && atoi(getenv("CONTROL")); const double secs = getenv("SECS") ? atof(getenv("SECS")) : 15, t0 = now(); seq = (c > 2 ? strtoul(a[2], 0, 0) : 1) + 16;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { printf("%s\nFAIL\n", dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (PFN_vkGetInstanceProcAddr)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (PFN_vkGetInstanceProcAddr)dlsym(h, "vkGetInstanceProcAddr"); if (!gi) { puts("not a Vulkan library\nFAIL"); return 1; }
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
#define I(n) PFN_##n n = (PFN_##n)gi(in, #n)
  I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkGetPhysicalDeviceProperties); I(vkGetPhysicalDeviceFeatures); I(vkGetPhysicalDeviceQueueFamilyProperties); I(vkGetPhysicalDeviceImageFormatProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
  uint32_t n = 1; VkPhysicalDevice p; int er = vkEnumeratePhysicalDevices(in, &n, &p); if ((er && er != VK_INCOMPLETE) || !n) { printf("no device (%d)\nFAIL\n", er); return 1; }
  VkPhysicalDeviceProperties pp; vkGetPhysicalDeviceProperties(p, &pp); vkGetPhysicalDeviceMemoryProperties(p, &mp); VkPhysicalDeviceFeatures has; vkGetPhysicalDeviceFeatures(p, &has);
  VkQueueFamilyProperties qf[8]; n = 8; vkGetPhysicalDeviceQueueFamilyProperties(p, &n, qf); uint32_t family = 0; const VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
  while (family < n && (qf[family].queueFlags & need) != need) family++; if (family == n) { puts("no queue for graphics and compute\nFAIL"); return 1; }
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .synchronization2 = 1, .dynamicRendering = 1}; VkPhysicalDeviceFeatures ft = {.fragmentStoresAndAtomics = has.fragmentStoresAndAtomics};
  VkDeviceCreateInfo dc = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &ft}; CHECK(vkCreateDevice(p, &dc, 0, &d));
#define L(n) do { n = (PFN_##n)vkGetDeviceProcAddr(d, #n); if (!n) { printf("%s is missing\nFAIL\n", #n); return 1; } } while (0)
  L(vkGetDeviceQueue); L(vkCreateImage); L(vkDestroyImage); L(vkGetImageMemoryRequirements); L(vkAllocateMemory); L(vkFreeMemory); L(vkBindImageMemory); L(vkCreateImageView); L(vkDestroyImageView);
  L(vkCreateBuffer); L(vkDestroyBuffer); L(vkGetBufferMemoryRequirements); L(vkBindBufferMemory); L(vkCreateBufferView); L(vkDestroyBufferView); L(vkMapMemory); L(vkInvalidateMappedMemoryRanges); L(vkCreateSampler); L(vkCreateShaderModule);
  L(vkCreateDescriptorSetLayout); L(vkCreateDescriptorPool); L(vkAllocateDescriptorSets); L(vkUpdateDescriptorSets); L(vkCreatePipelineLayout); L(vkCreateGraphicsPipelines); L(vkCreateComputePipelines);
  L(vkCreateCommandPool); L(vkResetCommandPool); L(vkAllocateCommandBuffers); L(vkBeginCommandBuffer); L(vkEndCommandBuffer); L(vkQueueSubmit); L(vkQueueWaitIdle); L(vkGetImageSubresourceLayout);
  L(vkCmdPipelineBarrier2); L(vkCmdBeginRendering); L(vkCmdEndRendering); L(vkCmdBindPipeline); L(vkCmdBindDescriptorSets); L(vkCmdPushConstants); L(vkCmdSetViewport); L(vkCmdSetScissor); L(vkCmdDraw); L(vkCmdDispatch);
  L(vkCmdCopyBuffer); L(vkCmdCopyBufferToImage); L(vkCmdCopyImageToBuffer); L(vkCmdClearColorImage); L(vkCmdFillBuffer);
  vkGetDeviceQueue(d, family, 0, &q);

  // 0 image for reading, 1 image for writing, 2 texel buffer, 3 the same buffer for writing, 4 results of the compute shaders that read
  VkDescriptorType types[5] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER};
  VkDescriptorSetLayoutBinding lb[5]; VkDescriptorPoolSize ps[5]; for (uint32_t i = 0; i < 5; i++) { lb[i] = (VkDescriptorSetLayoutBinding){i, types[i], 1, stages}; ps[i] = (VkDescriptorPoolSize){types[i], 1}; }
  VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 5, .pBindings = lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkDescriptorPoolCreateInfo pc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 5, .pPoolSizes = ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &pc, 0, &dp));
  VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; CHECK(vkAllocateDescriptorSets(d, &da, &set));
  VkPushConstantRange range = {stages, 0, sizeof(Push)}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &range}; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE}; VkSampler sm; CHECK(vkCreateSampler(d, &sc, 0, &sm));
#define P(name) name, sizeof name
  if (!control) {
    p_read[0][0] = pixel(P(pixel_read00), formats[0]); p_read[0][1] = pixel(P(pixel_read01), formats[0]); p_read[0][2] = pixel(P(pixel_read02), formats[0]);
    p_read[1][0] = pixel(P(pixel_read10), formats[0]); p_read[1][1] = pixel(P(pixel_read11), formats[0]); p_read[1][2] = pixel(P(pixel_read12), formats[0]);
  } else {
    c_read[0][0] = compute(P(compute_read00)); c_read[0][1] = compute(P(compute_read01)); c_read[0][2] = compute(P(compute_read02));
    c_read[1][0] = compute(P(compute_read10)); c_read[1][1] = compute(P(compute_read11)); c_read[1][2] = compute(P(compute_read12));
  }
  p_write[0] = pixel(P(pixel_write0), formats[0]); p_write[1] = pixel(P(pixel_write1), formats[1]); if (has.fragmentStoresAndAtomics) p_write[2] = pixel(P(pixel_write2), VK_FORMAT_UNDEFINED);
  c_write[0] = compute(P(compute_write0)); c_write[1] = compute(P(compute_write1)); c_write[2] = compute(P(compute_write2));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = MAX_CMDS}; CHECK(vkAllocateCommandBuffers(d, &ca, cb));
  const VkDeviceSize most = MAXSIDE * MAXSIDE * 4;
  upload = make_buffer(most * (ROUNDS + 1), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VISIBLE, 0); 
  // Results: cached for the processor if there is such memory, then possibly not coherent, see run().
  const VkBufferUsageFlags back_usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT; const uint32_t back_flags = cached_flags(most * SHOTS, back_usage);
  back = make_buffer(most * SHOTS, back_usage, back_flags, 0); back_coherent = (back_flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
  printf("results in memory that is %scached for the processor and %scoherent\n", back_flags & CACHED ? "" : "NOT ", back_coherent ? "" : "not ");
  VkDescriptorBufferInfo bi = {back.b, 0, VK_WHOLE_SIZE}; VkWriteDescriptorSet wb = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 4, .descriptorCount = 1, .descriptorType = types[4], .pBufferInfo = &bi}; vkUpdateDescriptorSets(d, 1, &wb, 0, 0);
  if (!control) { // the images the pixel shaders draw to stay in the general layout
    start();
    for (int s = 0; s < 3; s++) for (int i = 0; i < SHOTS; i++) {
      shot[s][i] = make_image(formats[0], VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, sides[s], PLAIN, 0); Case k = {.img = &shot[s][i]};
      barrier(&k, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED);
    }
    submit(); CHECK(vkQueueWaitIdle(q));
  }

  static const VkImageUsageFlags usage[WRITERS] = {VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0};
  const VkBufferUsageFlags buffer_usage = VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  uint64_t wrong_right = 0, texels_right = 0; int cases = 0, skipped = 0, repeats = 0;
  printf("%s, %s\n", pp.deviceName, control ? "control: compute shaders read" : "pixel shaders read");
  for (int part = control ? 1 : 0; part <= (control ? 2 : 0); part++) {
    const double begun = now(), limit = control ? secs / 2 : secs; int stop = 0; repeats = 0;
    // Pixel shaders that write buffers come in a last turn of their own: the driver may wait more after the first one.
    for (int last = 0; last < 2; last++) for (int turn = 0; !turn || (!last && !stop); turn++) {
      for (int w = 0; w < WRITERS && !stop; w++) {
       const double tw = now(), w0 = waited, c0 = checked; const int before = cases;
       for (int s = 0; s < 3 && !stop; s++) for (int f = 0; f < 2 && !stop; f++) for (int kind = 0; kind <= KINDS && !stop; kind++) {
        const int texel = kind == KINDS, modes = w == HOST ? 1 : MODES; const uint32_t side = sides[s]; // the last kind is the texel buffer
        if ((texel && w == PASS) != last || (control && w == HOST) || (w == HOST && !texel && kind != PLAIN)) continue;
        if (side == MAXSIDE && (f != ((w + turn) & 1) || (!texel && w != HOST && kind != (w + turn) % KINDS))) continue;
        VkImageFormatProperties fp;
        if ((texel && side * side > pp.limits.maxTexelBufferElements) || (texel && w == PASS && !has.fragmentStoresAndAtomics) ||
            (w == HOST && !texel && (vkGetPhysicalDeviceImageFormatProperties(p, formats[f], VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_LINEAR, VK_IMAGE_USAGE_SAMPLED_BIT, 0, &fp) || fp.maxExtent.width < side || fp.maxExtent.height < side))) {
          if (!turn && part < 2) { printf("not possible here: %s, %s, %s, %u squared\n", writer_name[w], texel ? "texel buffer" : "linear image", format_name[f], side); skipped++; } continue;
        }
        Img img; Buf buf; VkBufferView view = VK_NULL_HANDLE; Case k = {.writer = w, .kind = kind, .format = f, .side = side};
        VkDescriptorImageInfo ii[2]; VkDescriptorBufferInfo sb; VkWriteDescriptorSet wd[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1}}; int nw = 1;
        if (texel) {
          buf = make_buffer((VkDeviceSize)side * side * 4, buffer_usage, w == HOST ? VISIBLE : 0, w == HOST ? 0 : LOCAL); k.buf = &buf;
          VkBufferViewCreateInfo vi = {VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, .buffer = buf.b, .format = formats[f], .range = VK_WHOLE_SIZE}; CHECK(vkCreateBufferView(d, &vi, 0, &view));
          sb = (VkDescriptorBufferInfo){buf.b, 0, VK_WHOLE_SIZE}; wd[0].dstBinding = 2; wd[0].descriptorType = types[2]; wd[0].pTexelBufferView = &view; wd[1].dstBinding = 3; wd[1].descriptorType = types[3]; wd[1].pBufferInfo = &sb; nw = 2;
        } else {
          img = make_image(formats[f], VK_IMAGE_USAGE_SAMPLED_BIT | usage[w], side, kind, w == HOST); k.img = &img;
          ii[0] = (VkDescriptorImageInfo){sm, img.v, VK_IMAGE_LAYOUT_GENERAL}; ii[1] = (VkDescriptorImageInfo){VK_NULL_HANDLE, img.v, VK_IMAGE_LAYOUT_GENERAL};
          wd[0].dstBinding = 0; wd[0].descriptorType = types[0]; wd[0].pImageInfo = &ii[0]; wd[1].dstBinding = 1; wd[1].descriptorType = types[1]; wd[1].pImageInfo = &ii[1]; if (w == COMPUTE) nw = 2;
        }
        vkUpdateDescriptorSets(d, nw, wd, 0, 0); // the GPU is idle, and all command buffers are recorded again
        for (int r = texel ? TEXELS : FETCH; r < (texel ? READERS : TEXELS); r++) for (int m = 0; m < modes; m++) {
          k.reader = r; k.mode = w == HOST ? MANY_SUBMITS : m;
          for (int again = 0; again < (side == MAXSIDE ? 1 : side == 16 ? 4 : 2); again++) run(&k, s, part);
          cases += !turn;
        }
        if (view) vkDestroyBufferView(d, view, 0); if (texel) free_buffer(&buf); else free_image(&img);
        if (turn && now() - begun > limit) stop = 1;
       }
       if (!turn && cases > before) printf("%s%s: %d cases, %.2f s, waited %.2f s, checked %.2f s\n", writer_name[w], last ? " into a texel buffer" : "", cases - before, now() - tw, waited - w0, checked - c0);
      }
      if (!last) { repeats = turn + 1; if (now() - begun > limit) stop = 1; }
      if (last || stop) { stop = 0; break; }
    }
    if (part == 1) { wrong_right = old + other; texels_right = texels; if (wrong_right) break; old = other = texels = 0; shown = 0; puts("now without the shader read in the barrier, wrong texels are expected"); }
  }
  if (control) {
    if (wrong_right) { printf("compute shaders with the right barrier: %llu of %llu texels wrong, so this control says nothing\nFAIL\n", (unsigned long long)wrong_right, (unsigned long long)texels_right); return 1; }
    printf("compute shaders with the right barrier: 0 of %llu texels wrong\n", (unsigned long long)texels_right);
    printf("without the shader read: %llu of %llu texels old, %llu otherwise wrong, %.1f s\n", (unsigned long long)old, (unsigned long long)texels, (unsigned long long)other, now() - t0);
    printf("CONTROL: %s\n", old ? "this test can see old texels" : "no old texel seen, an OK of the normal run proves little"); return 3;
  }
  printf("%d cases, %d not possible, %d turns, %llu texels, %llu old, %llu otherwise wrong, %.1f s\n%s\n", cases, skipped, repeats, (unsigned long long)texels, (unsigned long long)old, (unsigned long long)other, now() - t0, old + other ? "FAIL" : "OK");
  return old + other ? 1 : 0;
}
