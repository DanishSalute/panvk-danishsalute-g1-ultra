// Cost of a chain of tiny render passes: N passes (default 50), each one draws a fullscreen
// triangle to a small target and (READ=1) reads the previous pass's picture, writing it plus one,
// so pass i must hold i+1 and a missing wait shows in the CPU check of the last pass.
// Main number is wall clock per pass over many rounds; TS=1 also stamps the GPU around every pass.
// usage: passts <driver .so | libvulkan.so> [WxH | W H]     (size default 5x3)
// env: N=50 READ=1 SECONDARY=0 BARRIER=2 (0 none, READ=0 only | 1 colour-write to fragment-read |
//      2 all stages, all access) TS=0 SLEEP=<us between rounds> DRAWS=1 (0 = clear only)
//      DEPTH=0 ROUNDS=20 SWEEP=1 (BARRIER x SECONDARY round by round in this process, one line per combo)
// Second scene, TARGETS=1..6: N passes, each clears that many targets and depth, draws DRAWS (1..63) fullscreen
// layers that add up, and stores everything. The targets in this order: 4 x RGBA8, RG16F, R32F (six are 24 bytes per
// pixel). The CPU checks every target and the depth of the last pass of every round, N=1 checks every pass. Default
// size 1920x1080. READ and SECONDARY do not count here.
//      FBLEND=1 (blend R32F too, off because that needs a shader on some drivers) MAXMS=500 (refuses more GPU time
//      than this without a rest, SLEEP=0 makes all rounds one piece) BREAK=1..7 (damages 32x32 pixels of that target,
//      7 = depth, the check must find 1024 wrong pixels there and nowhere else)
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { RING = 4, MAXN = 512 };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define FN(n) static PFN_##n n
FN(vkGetDeviceQueue); FN(vkGetPhysicalDeviceProperties); FN(vkCreateImage); FN(vkGetImageMemoryRequirements);
FN(vkAllocateMemory); FN(vkBindImageMemory); FN(vkCreateImageView); FN(vkCreateBuffer);
FN(vkGetBufferMemoryRequirements); FN(vkBindBufferMemory); FN(vkMapMemory); FN(vkCreateShaderModule);
FN(vkCreatePipelineLayout); FN(vkCreateGraphicsPipelines); FN(vkCreateCommandPool); FN(vkResetCommandPool);
FN(vkAllocateCommandBuffers); FN(vkBeginCommandBuffer); FN(vkEndCommandBuffer); FN(vkCmdPipelineBarrier);
FN(vkCmdBeginRendering); FN(vkCmdEndRendering); FN(vkCmdBindPipeline); FN(vkCmdBindDescriptorSets);
FN(vkCmdDraw); FN(vkCmdExecuteCommands); FN(vkCmdCopyImageToBuffer); FN(vkCmdClearColorImage);
FN(vkCmdClearDepthStencilImage); FN(vkQueueSubmit); FN(vkQueueWaitIdle);
FN(vkCreateQueryPool); FN(vkCmdResetQueryPool); FN(vkCmdWriteTimestamp); FN(vkGetQueryPoolResults);
FN(vkCreateDescriptorSetLayout); FN(vkCreateDescriptorPool); FN(vkAllocateDescriptorSets);
FN(vkUpdateDescriptorSets); FN(vkCreateSampler); FN(vkCmdClearAttachments);
#undef FN
#define LD(n) n = (PFN_##n)gd(d, #n)
static const uint32_t passts_vs[] =
#include "shaders/passts_vs.inc"
;
static const uint32_t passts_read[] =
#include "shaders/passts_read.inc"
;
static const uint32_t passts_flat[] =
#include "shaders/passts_flat.inc"
;
static const uint32_t passts_mrt_vert[] =
#include "shaders/passts_mrt_vert.inc"
;
static const uint32_t passts_mrt_frag[] =
#include "shaders/passts_mrt_frag.inc"
;
static VkDevice d;
static VkQueue q;
static VkPhysicalDeviceMemoryProperties mp;
static VkCommandPool cp, cp2;
static VkCommandBuffer prim, *sec;
static VkImage ring[RING], seed, zimg;
static VkImageView ringv[RING], seedv, zv;
static VkBuffer buf;
static uint32_t *px;
static VkSampler samp;
static VkPipelineLayout pl;
static VkPipeline pipe_[2][2]; /* [read][depth] */
static VkDescriptorSet *sets;
static VkQueryPool qp;
static uint32_t W, H;
static int N, GEN_TS, badrounds;
static float tsperiod = 1.0f;
typedef struct { int read, secondary, barrier, depth, draws; } Cfg;
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
static int envint(const char *n, int def) { const char *s = getenv(n); return s ? atoi(s) : def; }
static uint32_t memtype(uint32_t bits, uint32_t want) {
  uint32_t t = 0;
  while (t < mp.memoryTypeCount && (!((bits >> t) & 1) || (mp.memoryTypes[t].propertyFlags & want) != want)) t++;
  if (t == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", want); _exit(1); }
  return t;
}
static void make_image(VkFormat fm, VkImageUsageFlags usage, VkImage *img, VkImageView *view, VkImageAspectFlags aspect) {
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = usage};
  VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  CHECK(vkCreateImage(d, &ci, 0, img)); vkGetImageMemoryRequirements(d, *img, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = memtype(mr.memoryTypeBits, 1);
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, *img, m, 0));
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = *img, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm, .subresourceRange = {aspect, 0, 1, 0, 1}};
  CHECK(vkCreateImageView(d, &vi, 0, view));
}
static VkShaderModule module(const uint32_t *code, uint32_t size) {
  VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
  VkShaderModule s; CHECK(vkCreateShaderModule(d, &si, 0, &s)); return s;
}
static void make_pipe(int read, int depth) {
  VkPipelineShaderStageCreateInfo ss[2] = {
    {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = module(passts_vs, sizeof passts_vs), .pName = "main"},
    {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = module(read ? passts_read : passts_flat, read ? sizeof passts_read : sizeof passts_flat), .pName = "main"}};
  VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkViewport vp = {0, 0, (float)W, (float)H, 0, 1}; VkRect2D sr = {{0, 0}, {W, H}};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1, .cullMode = VK_CULL_MODE_NONE};
  VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkFormat fm = VK_FORMAT_R32_UINT;
  VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15};
  VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at};
  VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm, .depthAttachmentFormat = depth ? VK_FORMAT_D32_SFLOAT : 0};
  VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
  VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .layout = pl};
  if (depth) gp.pDepthStencilState = &zs;
  CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe_[read][depth]));
}
static void barrier_between(VkCommandBuffer cb, const Cfg *cfg, VkImage img, int mode) {
  if (!mode) return;
  VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (mode == 1) {
    VkImageMemoryBarrier ib[2];
    ib[0] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_SHADER_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img, .subresourceRange = range};
    uint32_t cnt = 1;
    VkPipelineStageFlags stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    if (cfg->depth) {
      ib[1] = ib[0];
      ib[1].image = zimg;
      ib[1].subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
      ib[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
      ib[1].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
      stages |= VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
      cnt = 2;
    }
    vkCmdPipelineBarrier(cb, stages & ~VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | (cfg->depth ? (VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT) : 0), 0, 0, 0, 0, 0, cnt, ib);
  } else {
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img, .subresourceRange = range};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, 0, 1, &ib);
  }
}
/* One round: record the chain, submit, wait. Returns wall microseconds per pass.
   If ts != NULL, appends per-pass GPU timestamp microseconds to ts[*nts..] (capacity N). */
static double run_round(const Cfg *cfg, double *ts, int *nts) {
  CHECK(vkResetCommandPool(d, cp, 0));
  if (cfg->secondary) CHECK(vkResetCommandPool(d, cp2, 0));
  VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  CHECK(vkBeginCommandBuffer(prim, &bi));
  if (GEN_TS) vkCmdResetQueryPool(prim, qp, 0, (uint32_t)N + 1);
  if (GEN_TS) vkCmdWriteTimestamp(prim, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 0);
  VkFormat fm = VK_FORMAT_R32_UINT;
  for (int i = 0; i < N; i++) {
    VkImage cur = ring[i % RING];
    VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ringv[i % RING], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    ra.clearValue.color.uint32[0] = cfg->draws > 0 ? 0xDEAD0000u + (uint32_t)i : (cfg->read ? (uint32_t)(i + 1) : 1u);
    VkRenderingAttachmentInfo za = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = zv, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    za.clearValue.depthStencil.depth = 1.0f;
    VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {W, H}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra};
    if (cfg->depth) rn.pDepthAttachment = &za;
    if (cfg->secondary) {
      /* Secondary only binds and draws; the primary opens the rendering and executes it. */
      VkCommandBufferInheritanceRenderingInfo ir = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm, .depthAttachmentFormat = cfg->depth ? VK_FORMAT_D32_SFLOAT : 0, .rasterizationSamples = 1};
      VkCommandBufferInheritanceInfo ih = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, .pNext = &ir};
      VkCommandBufferBeginInfo sb = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT | VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, .pInheritanceInfo = &ih};
      VkCommandBuffer x = sec[i]; CHECK(vkBeginCommandBuffer(x, &sb));
      vkCmdBindPipeline(x, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_[cfg->read][cfg->depth]);
      vkCmdBindDescriptorSets(x, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &sets[i], 0, 0);
      for (int k = 0; k < cfg->draws; k++) vkCmdDraw(x, 3, 1, 0, 0);
      CHECK(vkEndCommandBuffer(x));
      rn.flags = VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT;
      vkCmdBeginRendering(prim, &rn); vkCmdExecuteCommands(prim, 1, &x); vkCmdEndRendering(prim);
    } else {
      vkCmdBeginRendering(prim, &rn);
      vkCmdBindPipeline(prim, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_[cfg->read][cfg->depth]);
      vkCmdBindDescriptorSets(prim, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &sets[i], 0, 0);
      for (int k = 0; k < cfg->draws; k++) vkCmdDraw(prim, 3, 1, 0, 0);
      vkCmdEndRendering(prim);
    }
    if (GEN_TS) vkCmdWriteTimestamp(prim, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, (uint32_t)i + 1);
    if (i + 1 < N) barrier_between(prim, cfg, cur, cfg->barrier);
  }
  VkImage last = ring[(N - 1) % RING];
  VkMemoryBarrier cb1 = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
  vkCmdPipelineBarrier(prim, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &cb1, 0, 0, 0, 0);
  VkBufferImageCopy co = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {W, H, 1}};
  vkCmdCopyImageToBuffer(prim, last, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &co);
  VkMemoryBarrier cb2 = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(prim, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &cb2, 0, 0, 0, 0);
  CHECK(vkEndCommandBuffer(prim));
  VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &prim};
  double t0 = now_us();
  CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
  double wall = (now_us() - t0) / N;
  if (GEN_TS && ts) {
    uint64_t *res = malloc(((size_t)N + 1) * sizeof *res);
    if (res && !vkGetQueryPoolResults(d, qp, 0, (uint32_t)N + 1, ((size_t)N + 1) * sizeof *res, res, sizeof(uint64_t), 0))
      for (int i = 0; i < N; i++) ts[(*nts)++] = (double)(res[i + 1] - res[i]) * tsperiod / 1000.0;
    free(res);
  }
  uint32_t want = cfg->read ? (uint32_t)N : 1u;
  long wrong = 0; uint32_t first = 0, got = 0;
  for (uint32_t w = 0; w < W * H; w++) if (px[w] != want) { if (!wrong) { first = w; got = px[w]; } wrong++; }
  if (wrong) { if (badrounds++ < 5) printf("round check: %ld wrong pixels, first at %u got %u want %u (READ=%d BARRIER=%d SECONDARY=%d)\n", wrong, first, got, want, cfg->read, cfg->barrier, cfg->secondary); }
  return wall;
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static void stats(const double *in, int n, double *med, double *fast, double *slow, double *mn, double *mx) {
  double *v = malloc((size_t)n * sizeof *v); memcpy(v, in, (size_t)n * sizeof *v); qsort(v, (size_t)n, sizeof *v, cmpd);
  int k = n / 10; if (!k) k = 1;
  double f = 0, s = 0;
  for (int i = 0; i < k; i++) { f += v[i]; s += v[n - 1 - i]; }
  *med = n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2.0; *fast = f / k; *slow = s / k; *mn = v[0]; *mx = v[n - 1];
  free(v);
}
typedef struct { Cfg cfg; double *wall, *ts; int nw, nt; } Res;
static void print_line(const char *drv, const Res *r, int rounds) {
  double med, fast, slow, mn, mx;
  stats(r->wall, r->nw, &med, &fast, &slow, &mn, &mx);
  const char *ahead = getenv("PANVK_VERTEX_AHEAD");
  printf("passts driver=%s WxH=%ux%u N=%d READ=%d SECONDARY=%d BARRIER=%d DEPTH=%d DRAWS=%d TS=%d SLEEP=%d rounds=%d PANVK_VERTEX_AHEAD=%s wall_us_per_pass med=%.2f fast10=%.2f slow10=%.2f min=%.2f max=%.2f",
         drv, W, H, N, r->cfg.read, r->cfg.secondary, r->cfg.barrier, r->cfg.depth, r->cfg.draws, GEN_TS, envint("SLEEP", 0), rounds, ahead ? ahead : "-",
         med, fast, slow, mn, mx);
  if (r->nt) { double m2, f2, s2, n2, x2; stats(r->ts, r->nt, &m2, &f2, &s2, &n2, &x2); printf(" ts_us_per_pass med=%.2f fast10=%.2f slow10=%.2f min=%.2f max=%.2f", m2, f2, s2, n2, x2); }
  else printf(" ts=na");
  printf(" check=%s\n", badrounds ? "FAIL" : "OK");
}
/* ---- the scene with many targets ---- */
static const VkFormat mrt_fmt[6] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R32_SFLOAT};
static VkImage mimg[7]; static VkImageView mview[7]; /* the last one is the depth */
static uint16_t half_of(uint32_t v) { int e = 31 - __builtin_clz(v); return (uint16_t)((e + 15) << 10 | ((v << 10 >> e) & 1023)); }
static uint32_t float_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
/* what DRAWS layers of passts_mrt.frag add up to */
static uint32_t mrt_want(int t, uint32_t x, uint32_t y, uint32_t draws) {
  if (t < 4) { uint32_t h = x + y * 2 + (x >> 4) * 3 + (y >> 4) + (uint32_t)t, v = 0; for (uint32_t k = 0; k < 4; k++) v |= draws * (((h + k) & 3) + 1) << (8 * k); return v; }
  if (t == 4) return half_of(draws * ((x >> 6) + 1)) | (uint32_t)half_of(draws * ((y >> 6) + 1)) << 16;
  if (t == 5) return float_bits((float)(draws * ((y >> 2) * 512 + (x >> 2) + 1)));
  return float_bits(1.0f - (float)draws / 1024.0f);
}
static void mrt_check(int targets, int draws, int round) {
  for (int t = 0; t < 7; t++) {
    if (t >= targets && t < 6) continue;
    const uint32_t *v = px + (size_t)W * H * t; long wrong = 0; uint32_t fx = 0, fy = 0, got = 0;
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) if (v[(size_t)y * W + x] != mrt_want(t, x, y, (uint32_t)draws)) { if (!wrong++) { fx = x; fy = y; got = v[(size_t)y * W + x]; } }
    if (wrong) { if (badrounds++ < 10) printf("round %d target %d%s: %ld wrong pixels, first at %u,%u got %#x want %#x\n", round, t + 1, t == 6 ? " (depth)" : "", wrong, fx, fy, got, mrt_want(t, fx, fy, (uint32_t)draws)); }
  }
}
/* n passes in one submit, then the copy for the check in a second one that is not timed. Returns wall us per pass. */
static double mrt_round(VkPipeline pipe, int targets, int draws, int n, int barrier, int brk, int round, double *ts) {
  CHECK(vkResetCommandPool(d, cp, 0));
  VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &prim};
  CHECK(vkBeginCommandBuffer(prim, &bi));
  if (GEN_TS) { vkCmdResetQueryPool(prim, qp, 0, 2); vkCmdWriteTimestamp(prim, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 0); }
  VkRenderingAttachmentInfo ra[7];
  for (int t = 0; t < 7; t++) ra[t] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = mview[t], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
  ra[6].clearValue.depthStencil.depth = 1.0f;
  VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {W, H}}, .layerCount = 1, .colorAttachmentCount = (uint32_t)targets, .pColorAttachments = ra, .pDepthAttachment = &ra[6]};
  const VkAccessFlags cz = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, all = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  const VkPipelineStageFlags out = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
  VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = barrier == 1 ? cz : all, .dstAccessMask = barrier == 1 ? cz | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT : all};
  const VkPipelineStageFlags st = barrier == 1 ? out : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  for (int i = 0; i < n; i++) {
    vkCmdBeginRendering(prim, &rn);
    vkCmdBindPipeline(prim, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    for (int k = 0; k < draws; k++) vkCmdDraw(prim, 3, 1, 0, (uint32_t)k);
    if (brk && i == n - 1) {
      VkClearAttachment ca = {.aspectMask = brk == 7 ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, .colorAttachment = brk == 7 ? 0 : (uint32_t)brk - 1};
      VkClearRect cr = {{{32, 32}, {32, 32}}, 0, 1};
      vkCmdClearAttachments(prim, 1, &ca, 1, &cr);
    }
    vkCmdEndRendering(prim);
    if (i + 1 < n) vkCmdPipelineBarrier(prim, st, st, 0, 1, &mb, 0, 0, 0, 0);
  }
  if (GEN_TS) vkCmdWriteTimestamp(prim, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 1);
  CHECK(vkEndCommandBuffer(prim));
  double t0 = now_us();
  CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
  double wall = (now_us() - t0) / n;
  uint64_t res[2];
  if (GEN_TS) { CHECK(vkGetQueryPoolResults(d, qp, 0, 2, sizeof res, res, 8, VK_QUERY_RESULT_64_BIT)); *ts = (double)(res[1] - res[0]) * tsperiod / 1000.0 / n; }
  CHECK(vkResetCommandPool(d, cp, 0)); CHECK(vkBeginCommandBuffer(prim, &bi));
  VkMemoryBarrier b1 = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = cz, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
  vkCmdPipelineBarrier(prim, out, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &b1, 0, 0, 0, 0);
  for (int t = 0; t < 7; t++) {
    if (t >= targets && t < 6) continue;
    VkBufferImageCopy co = {.bufferOffset = (uint64_t)W * H * 4 * t, .imageSubresource = {t == 6 ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {W, H, 1}};
    vkCmdCopyImageToBuffer(prim, mimg[t], VK_IMAGE_LAYOUT_GENERAL, buf, 1, &co);
  }
  VkMemoryBarrier b2 = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(prim, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &b2, 0, 0, 0, 0);
  CHECK(vkEndCommandBuffer(prim)); CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
  mrt_check(targets, draws, round);
  return wall;
}
static int mrt_main(const char *drv, PFN_vkGetPhysicalDeviceFormatProperties fp, VkPhysicalDevice p, int targets, int draws, int rounds, int sleepus, int barrier) {
  const int fblend = envint("FBLEND", 0), brk = envint("BREAK", 0); const double maxms = envint("MAXMS", 500);
  if (targets < 1 || targets > 6 || draws < 1 || draws > 63 || barrier < 1 || W < 64 || H < 64 || W > 2048 || H > 2048 || brk < 0 || brk > 7 || (brk > targets && brk < 7)) {
    printf("bad config: TARGETS=%d (1..6) DRAWS=%d (1..63) BARRIER=%d (1, 2) %ux%u (64 to 2048) BREAK=%d\nFAIL\n", targets, draws, barrier, W, H, brk); return 2;
  }
  for (int t = 0; t < targets; t++) {
    VkFormatProperties f; fp(p, mrt_fmt[t], &f);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | (t < 5 || fblend ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT : 0);
    if ((f.optimalTilingFeatures & need) != need) { printf("format %d cannot be used that way by this driver\nFAIL\n", mrt_fmt[t]); return 1; }
  }
  for (int t = 0; t < 7; t++) make_image(t == 6 ? VK_FORMAT_D32_SFLOAT : mrt_fmt[t], (t == 6 ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT) | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, &mimg[t], &mview[t], t == 6 ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT);
  VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (uint64_t)W * H * 4 * 7, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
  VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  CHECK(vkCreateBuffer(d, &bc, 0, &buf)); vkGetBufferMemoryRequirements(d, buf, &mr);
  uint32_t want = 6; /* cached if there is such a type, the check reads 58 MB */
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++) if ((mr.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & 14) == 14) want = 14;
  ma.allocationSize = mr.size; ma.memoryTypeIndex = memtype(mr.memoryTypeBits, want);
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  uint32_t spec = (uint32_t)fblend; VkSpecializationMapEntry me = {0, 0, 4}; VkSpecializationInfo si = {1, &me, 4, &spec};
  VkPipelineShaderStageCreateInfo ss[2] = {
    {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = module(passts_mrt_vert, sizeof passts_mrt_vert), .pName = "main"},
    {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = module(passts_mrt_frag, sizeof passts_mrt_frag), .pName = "main", .pSpecializationInfo = &si}};
  VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkViewport vp = {0, 0, (float)W, (float)H, 0, 1}; VkRect2D sr = {{0, 0}, {W, H}};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1, .cullMode = VK_CULL_MODE_NONE};
  VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineColorBlendAttachmentState at[6];
  for (int t = 0; t < 6; t++) at[t] = (VkPipelineColorBlendAttachmentState){.blendEnable = t < 5 || fblend, .srcColorBlendFactor = VK_BLEND_FACTOR_ONE, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE, .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .colorWriteMask = 15};
  VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = (uint32_t)targets, .pAttachments = at};
  VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = (uint32_t)targets, .pColorAttachmentFormats = mrt_fmt, .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT};
  VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
  VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .layout = pl};
  VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca, &prim));
  if (GEN_TS) { VkQueryPoolCreateInfo qc = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2}; CHECK(vkCreateQueryPool(d, &qc, 0, &qp)); }
  { /* all images to GENERAL */
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(prim, &bi));
    VkImageMemoryBarrier ib[7];
    for (int t = 0; t < 7; t++) ib[t] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = mimg[t], .subresourceRange = {t == 6 ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vkCmdPipelineBarrier(prim, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 7, ib);
    CHECK(vkEndCommandBuffer(prim)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &prim}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
  }
  Res r = {.wall = malloc((size_t)rounds * sizeof(double)), .ts = malloc((size_t)rounds * sizeof(double))}; double x = 0;
  /* One pass first: it warms up and tells how long the rest will load the GPU without a break. */
  double one = mrt_round(pipe, targets, draws, 1, barrier, brk, -1, &x), ms_piece = one * N * (sleepus ? 1 : rounds) / 1000.0;
  if (ms_piece > maxms) { printf("first pass %.0f us, so %.0f ms of load in one piece, more than MAXMS=%.0f: use a smaller N or ROUNDS\nFAIL\n", one, ms_piece, maxms); return 2; }
  for (int i = 0; i < rounds; i++) {
    if (sleepus) usleep((useconds_t)sleepus);
    r.wall[r.nw++] = mrt_round(pipe, targets, draws, N, barrier, brk, i, &x);
    if (GEN_TS) r.ts[r.nt++] = x;
  }
  double med, fast, slow, mn, mx; stats(r.wall, r.nw, &med, &fast, &slow, &mn, &mx);
  const char *full = getenv("PANVK_FULL_TILE_MEM");
  printf("passts driver=%s WxH=%ux%u TARGETS=%d DRAWS=%d N=%d BARRIER=%d FBLEND=%d SLEEP=%d rounds=%d PANVK_FULL_TILE_MEM=%s wall_us_per_pass med=%.2f fast10=%.2f slow10=%.2f min=%.2f max=%.2f", drv, W, H, targets, draws, N, barrier, fblend, sleepus, rounds, full ? full : "-", med, fast, slow, mn, mx);
  if (r.nt) { stats(r.ts, r.nt, &med, &fast, &slow, &mn, &mx); printf(" ts_us_per_pass med=%.2f fast10=%.2f slow10=%.2f min=%.2f max=%.2f", med, fast, slow, mn, mx); }
  printf(" check=%s\n%s\n", badrounds ? "FAIL" : "OK", badrounds ? "FAIL" : "OK");
  return badrounds != 0;
}
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  if (c < 2) { printf("usage: passts <driver .so | libvulkan.so> [WxH | W H]\nFAIL\n"); return 2; }
  const int targets = envint("TARGETS", 0);
  W = targets ? 1920 : 5; H = targets ? 1080 : 3;
  const char *sz = c > 2 ? a[2] : getenv("SIZE");
  if (sz) { const char *x = strchr(sz, 'x'); if (x) { W = (uint32_t)atoi(sz); H = (uint32_t)atoi(x + 1); } else { W = (uint32_t)atoi(sz); H = c > 3 ? (uint32_t)atoi(a[3]) : W; } }
  N = envint("N", 50);
  int rounds = envint("ROUNDS", 20), sleepus = envint("SLEEP", 0), sweep = envint("SWEEP", 0);
  Cfg base;
  base.read = envint("READ", 1); base.secondary = envint("SECONDARY", 0); base.barrier = envint("BARRIER", 2);
  base.depth = envint("DEPTH", 0); base.draws = envint("DRAWS", 1);
  GEN_TS = envint("TS", 0);
  if (!W || !H || N < 1 || N > MAXN || rounds < 1 || base.read < 0 || base.read > 1 || base.secondary < 0 || base.secondary > 1 ||
      base.barrier < 0 || base.barrier > 2 || base.depth < 0 || base.depth > 1 || base.draws < 0 || sleepus < 0 ||
      (base.read && !base.barrier)) {
    printf("bad config: WxH=%ux%u N=%d ROUNDS=%d READ=%d BARRIER=%d (BARRIER=0 only with READ=0)\nFAIL\n", W, H, N, rounds, base.read, base.barrier);
    return 2;
  }
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  if (!gi) { printf("no vkGetInstanceProcAddr in %s\nFAIL\n", a[1]); return 1; }
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t np = 1; VkPhysicalDevice p;
  CHECK(((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &np, &p));
  ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  VkPhysicalDeviceProperties pp; ((PFN_vkGetPhysicalDeviceProperties)gi(in, "vkGetPhysicalDeviceProperties"))(p, &pp);
  tsperiod = pp.limits.timestampPeriod ? pp.limits.timestampPeriod : 1.0f;
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
  VkPhysicalDeviceFeatures ind = {.independentBlend = 1}; if (targets) di.pEnabledFeatures = &ind; /* R32F is not blended */
  CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
#define NEED(n) do { LD(n); if (!n) { printf("missing %s\nFAIL\n", #n); return 1; } } while (0)
  NEED(vkGetDeviceQueue); NEED(vkCreateImage); NEED(vkGetImageMemoryRequirements); NEED(vkAllocateMemory);
  NEED(vkBindImageMemory); NEED(vkCreateImageView); NEED(vkCreateBuffer); NEED(vkGetBufferMemoryRequirements);
  NEED(vkBindBufferMemory); NEED(vkMapMemory); NEED(vkCreateShaderModule); NEED(vkCreatePipelineLayout);
  NEED(vkCreateGraphicsPipelines); NEED(vkCreateCommandPool); NEED(vkResetCommandPool); NEED(vkAllocateCommandBuffers);
  NEED(vkBeginCommandBuffer); NEED(vkEndCommandBuffer); NEED(vkCmdPipelineBarrier); NEED(vkCmdBeginRendering);
  NEED(vkCmdEndRendering); NEED(vkCmdBindPipeline); NEED(vkCmdBindDescriptorSets); NEED(vkCmdDraw);
  NEED(vkCmdCopyImageToBuffer); NEED(vkQueueSubmit); NEED(vkQueueWaitIdle);
  NEED(vkCreateDescriptorSetLayout); NEED(vkCreateDescriptorPool); NEED(vkAllocateDescriptorSets);
  NEED(vkUpdateDescriptorSets); NEED(vkCreateSampler);
#undef NEED
  LD(vkCmdExecuteCommands); LD(vkCmdClearColorImage); LD(vkCmdClearDepthStencilImage);
  LD(vkCreateQueryPool); LD(vkCmdResetQueryPool); LD(vkCmdWriteTimestamp); LD(vkGetQueryPoolResults);
  if ((base.secondary || sweep) && !vkCmdExecuteCommands) { printf("missing vkCmdExecuteCommands for SECONDARY\nFAIL\n"); return 1; }
  if (!vkCmdClearColorImage || !vkCmdClearDepthStencilImage) { printf("missing clear functions\nFAIL\n"); return 1; }
  if (GEN_TS && (!vkCreateQueryPool || !vkCmdResetQueryPool || !vkCmdWriteTimestamp || !vkGetQueryPoolResults)) {
    printf("note: timestamp functions missing, continuing with wall clock only\n"); GEN_TS = 0;
  }
  vkGetDeviceQueue(d, 0, 0, &q);
  if (targets) {
    LD(vkCmdClearAttachments); if (!vkCmdClearAttachments) { printf("missing vkCmdClearAttachments\nFAIL\n"); return 1; }
    return mrt_main(a[1], (PFN_vkGetPhysicalDeviceFormatProperties)gi(in, "vkGetPhysicalDeviceFormatProperties"), p, targets, base.draws, rounds, sleepus, base.barrier);
  }
  VkFormat fm = VK_FORMAT_R32_UINT;
  for (int i = 0; i < RING; i++) make_image(fm, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, &ring[i], &ringv[i], VK_IMAGE_ASPECT_COLOR_BIT);
  make_image(fm, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, &seed, &seedv, VK_IMAGE_ASPECT_COLOR_BIT);
  make_image(VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, &zimg, &zv, VK_IMAGE_ASPECT_DEPTH_BIT);
  VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (uint64_t)W * H * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
  VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  CHECK(vkCreateBuffer(d, &bc, 0, &buf)); vkGetBufferMemoryRequirements(d, buf, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = memtype(mr.memoryTypeBits, 6);
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf, m, 0));
  CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_NEAREST, .minFilter = VK_FILTER_NEAREST, .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST};
  CHECK(vkCreateSampler(d, &sci, 0, &samp));
  VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT};
  VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb};
  VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl};
  CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  for (int rd = 0; rd < 2; rd++) for (int dp = 0; dp < 2; dp++) make_pipe(rd, dp);
  VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, (uint32_t)N};
  VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = (uint32_t)N, .poolSizeCount = 1, .pPoolSizes = &ps};
  VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp));
  sets = malloc((size_t)N * sizeof *sets);
  VkDescriptorSetLayout *layouts = malloc((size_t)N * sizeof *layouts);
  for (int i = 0; i < N; i++) layouts[i] = sl;
  VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = (uint32_t)N, .pSetLayouts = layouts};
  CHECK(vkAllocateDescriptorSets(d, &dai, sets));
  for (int i = 0; i < N; i++) {
    VkDescriptorImageInfo ii = {samp, i ? ringv[(i - 1) % RING] : seedv, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = sets[i], .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii};
    vkUpdateDescriptorSets(d, 1, &wr, 0, 0);
  }
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
  CHECK(vkAllocateCommandBuffers(d, &ca, &prim));
  if (sweep || base.secondary) {
    VkCommandPoolCreateInfo po2 = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = 0};
    CHECK(vkCreateCommandPool(d, &po2, 0, &cp2));
    VkCommandBufferAllocateInfo ca2 = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp2, .level = VK_COMMAND_BUFFER_LEVEL_SECONDARY, .commandBufferCount = (uint32_t)N};
    sec = malloc((size_t)N * sizeof *sec);
    CHECK(vkAllocateCommandBuffers(d, &ca2, sec));
  }
  if (GEN_TS) {
    VkQueryPoolCreateInfo qc = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = (uint32_t)N + 1};
    CHECK(vkCreateQueryPool(d, &qc, 0, &qp));
  }
  { /* one-time: all images to GENERAL, seed to 0, depth to 1 */
    CHECK(vkResetCommandPool(d, cp, 0));
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CHECK(vkBeginCommandBuffer(prim, &bi));
    VkImageMemoryBarrier ib[RING + 2];
    for (int i = 0; i < RING; i++) ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = ring[i], .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    ib[RING] = ib[0]; ib[RING].image = seed;
    ib[RING + 1] = ib[0]; ib[RING + 1].image = zimg; ib[RING + 1].subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(prim, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, RING + 2, ib);
    VkClearColorValue zero = {{0, 0, 0, 0}};
    VkImageSubresourceRange cr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(prim, seed, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &cr);
    VkClearDepthStencilValue dv = {1.0f, 0};
    VkImageSubresourceRange zr = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vkCmdClearDepthStencilImage(prim, zimg, VK_IMAGE_LAYOUT_GENERAL, &dv, 1, &zr);
    { /* full barrier so the first pass sees the clears */
      VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
      VkImageMemoryBarrier fb[2];
      fb[0] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = seed, .subresourceRange = cr};
      fb[1] = fb[0]; fb[1].image = zimg; fb[1].subresourceRange = zr;
      vkCmdPipelineBarrier(prim, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, 0, 2, fb);
    }
    CHECK(vkEndCommandBuffer(prim));
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &prim};
    CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
  }
  Res res[6]; int nres = 0;
  if (sweep) {
    int bs[3] = {1, 2, 0}, nb = base.read ? 2 : 3; /* READ=1: barriers 1,2; READ=0: 0,1,2 */
    for (int bi = 0; bi < nb; bi++) for (int sc = 0; sc < 2; sc++) {
      Res *r = &res[nres++];
      r->cfg = base; r->cfg.barrier = bs[bi]; r->cfg.secondary = sc;
      r->wall = malloc((size_t)rounds * sizeof *r->wall); r->ts = malloc((size_t)rounds * N * sizeof *r->ts); r->nw = r->nt = 0;
    }
    for (int i = 0; i < nres; i++) { int nt = 0; (void)run_round(&res[i].cfg, NULL, &nt); }
    for (int round = 0; round < rounds; round++)
      for (int i = 0; i < nres; i++) {
        if (sleepus) usleep((useconds_t)sleepus);
        res[i].wall[res[i].nw++] = run_round(&res[i].cfg, res[i].ts, &res[i].nt);
      }
  } else {
    Res *r = &res[nres++];
    r->cfg = base; r->wall = malloc((size_t)rounds * sizeof *r->wall); r->ts = malloc((size_t)rounds * N * sizeof *r->ts); r->nw = r->nt = 0;
    (void)run_round(&r->cfg, NULL, NULL);
    for (int round = 0; round < rounds; round++) {
      if (sleepus) usleep((useconds_t)sleepus);
      r->wall[r->nw++] = run_round(&r->cfg, r->ts, &r->nt);
    }
  }
  for (int i = 0; i < nres; i++) print_line(a[1], &res[i], rounds);
  if (badrounds) { puts("FAIL"); return 1; }
  puts("OK");
  return 0;
}
