// Picture test for depth LOAD in passes that draw into only some tiles (patch 0079):
// fill depth with a gradient (full area) and colour with a checker pattern,
// snapshot both, run a LOAD/STORE pass with small rectangles, read depth and
// colour back completely. Untouched pixels must be bit-identical to the
// snapshot, touched ones the rectangle depth/colour. Bit-exact on ours and on
// the phone's own driver (libvulkan.so).
// usage: zsloadtest <driver .so> [WxH]     env: ROUNDS=120 FMT=0(D32) 1(D32S8) 2(D24S8)
//   CLOAD=0 colour LOAD, colour checked (default 1=CLEAR, colour not checked)
//   ZTEST=1 depth LESS at z=0.72 inside the gradient (FMT=0 only; both
//     outcomes must happen or the run FAILs)
//   PARTIAL=1 test pass render area + scissor inset by odd offsets
//     (fill still full area; outside the area everything keeps the snapshot)
//   NODRAW=1  FULL=1  LAYERS=2 (one pass, layerCount=2: draws hit layer 0 only)
//   SECONDARY=1 draws in a secondary command buffer  NOCOLOR=1 no colour target
//   ZCLEAR=1 depth CLEAR instead of LOAD  STENCIL=1 stencil replace in draws
//   SLOADCLEAR=1 stencil CLEAR beside depth LOAD
//   SAMPLES=4 MSAA version: 32x16 cells drawn into 4x and single-sample
//     images, single-sample copied as reference then cleared to garbage;
//     test pass LOADs the 4x contents and resolves (colour AVERAGE, depth
//     SAMPLE_ZERO) over the garbage. ZSTORE=1 also stores the 4x depth
//     and runs the pass twice.
// TIME=1: no picture check; 30 runs of one small-draw pass with colour LOAD,
// GPU timestamps around the pass, prints med=<us>. Combine with ZTEST=,
// DEPTH=0 (no depth attachment) for the four proof cases.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
static const uint32_t vs[] =
#include "shaders/zsloadtest_vert.inc"
;
static const uint32_t fs[] =
#include "shaders/zsloadtest_frag.inc"
;
static int round_;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (round %d)\nFAIL\n", #x, r_, round_); _exit(1); } } while (0)
#define F(n) PFN_##n n
F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory);
F(vkBindImageMemory); F(vkBindBufferMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements);
F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines);
F(vkCreateCommandPool); F(vkAllocateCommandBuffers);
F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkResetCommandBuffer);
F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline);
F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdCopyImageToBuffer); F(vkCmdExecuteCommands);
F(vkQueueSubmit); F(vkCreateFence); F(vkWaitForFences); F(vkResetFences);
F(vkCreateQueryPool); F(vkCmdResetQueryPool); F(vkCmdWriteTimestamp); F(vkCmdCopyQueryPoolResults);
#undef F
static VkDevice d; static VkQueue q; static VkCommandBuffer cmd, sec;
static VkFence fe; static VkPipelineLayout pl;
static VkPipeline pipeFill, pipePattern, pipeDraw, pipeDrawMs, pipeFillMs, pipeNoDepth;
static VkImage imC, imZ, imCms, imZms, imCres, imZres;
static VkImageView ivC, ivCArr, ivC1, ivZ0, ivZArr, ivZ1, ivCms, ivZms, ivCres, ivZres;
static VkBuffer buf, bufS, bufC; static uint8_t *px, *pxS, *pxC;
static uint32_t W = 320, H = 180, layers = 1, seed = 2463534242u;
static int fmt, hasColor = 1, partial, nodraw, full, secondary, timeMode, samples = 1;
static float timestampPeriod = 1;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
static int envi(const char *n, int def) { const char *v = getenv(n); return v ? atoi(v) : def; }
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
static VkPhysicalDeviceMemoryProperties mp;
static const VkFormat zf[3] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT};
static VkRect2D fullArea(void) { VkRect2D a = {{0, 0}, {W, H}}; return a; }
static VkRect2D area(void) {
  if (!partial) return fullArea();
  VkRect2D a = {{37, 53}, {W > 200 ? W - 75 : W - 40, H > 200 ? H - 107 : H - 60}}; return a;
}
static VkImageAspectFlags zAspect(void) { return VK_IMAGE_ASPECT_DEPTH_BIT | (fmt ? VK_IMAGE_ASPECT_STENCIL_BIT : 0); }
static void runCmd(void) {
  CHECK(vkWaitForFences(d, 1, &fe, 1, 20000000000ull)); CHECK(vkResetFences(d, 1, &fe));
  VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
  CHECK(vkQueueSubmit(q, 1, &su, fe)); CHECK(vkWaitForFences(d, 1, &fe, 1, 20000000000ull));
}
static void beginCmd(void) {
  VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  CHECK(vkResetCommandBuffer(cmd, 0)); CHECK(vkBeginCommandBuffer(cmd, &bi));
}
/* One-time layout transition, called once right after image creation. */
static void transitionImage(VkImage img, VkImageAspectFlags aspect, uint32_t nLayers) {
  VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = 0, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = img, .subresourceRange = {aspect, 0, 1, 0, nLayers}};
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &mb);
}
/* Before a render pass: previous writes visible to the attachment stages. */
static void passBarrier(VkImage img, VkImageAspectFlags aspect, uint32_t nLayers) {
  VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = img, .subresourceRange = {aspect, 0, 1, 0, nLayers}};
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, 0, 0, 0, 0, 0, 1, &mb);
}
/* After a render pass, before reading the image with transfer copies. */
static void copyBarrier(VkImage img, VkImageAspectFlags aspect, uint32_t nLayers) {
  VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = img, .subresourceRange = {aspect, 0, 1, 0, nLayers}};
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &mb);
}
static void hostBarrier(void) {
  VkMemoryBarrier gb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &gb, 0, 0, 0, 0);
}
static void passBarriersMain(void) {
  passBarrier(imZ, zAspect(), layers);
  if (hasColor) passBarrier(imC, VK_IMAGE_ASPECT_COLOR_BIT, layers);
}
static void copyBarriersMain(void) {
  copyBarrier(imZ, zAspect(), layers);
  if (hasColor) copyBarrier(imC, VK_IMAGE_ASPECT_COLOR_BIT, layers);
}
struct push { float c[24]; float col[4]; };
static void drawCorners(VkCommandBuffer cb, const float corners[][4], int n, const float col[4]) {
  struct push p = {0};
  for (int i = 0; i < n * 4; i++) p.c[i] = corners[i / 4][i % 4];
  memcpy(p.col, col, sizeof p.col);
  vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof p, &p);
  vkCmdDraw(cb, n, 1, 0, 0);
}
static void drawRect(VkCommandBuffer cb, int x0, int y0, int x1, int y1, float z, const float col[4]) {
  float xa = 2.0f * x0 / W - 1, xb = 2.0f * x1 / W - 1, ya = 2.0f * y0 / H - 1, yb = 2.0f * y1 / H - 1;
  float c[6][4] = {{xa, ya, z, 1}, {xb, ya, z, 1}, {xa, yb, z, 1}, {xb, yb, z, 1}, {xa, yb, z, 1}, {xb, ya, z, 1}};
  drawCorners(cb, c, 6, col);
}
static void drawPattern(VkCommandBuffer cb) {
  float cA[4] = {0.2f, 0.4f, 0.6f, 1}, cB[4] = {0.8f, 0.3f, 0.1f, 1};
  for (uint32_t y = 0; y < H; y += 16) for (uint32_t x = 0; x < W; x += 32) {
    int x1 = x + 32 < W ? (int)x + 32 : (int)W, y1 = y + 16 < H ? (int)y + 16 : (int)H;
    drawRect(cb, x, y, x1, y1, 0.5f, ((x / 32) + (y / 16)) & 1 ? cB : cA);
  }
}
static VkPipeline mkPipe(VkShaderModule vmS[2], int testOn, VkCompareOp op, int stencil, int useDepth, int writeDepth, int smp, VkRect2D sc) {
  static const VkFormat cf = VK_FORMAT_R8G8B8A8_UNORM;
  VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vmS[0], .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = vmS[1], .pName = "main"}};
  VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkViewport vp = {0, 0, (float)W, (float)H, 0, 1};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
  VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = smp};
  VkStencilOpState sop = {.failOp = VK_STENCIL_OP_KEEP, .passOp = stencil ? VK_STENCIL_OP_REPLACE : VK_STENCIL_OP_KEEP, .depthFailOp = VK_STENCIL_OP_KEEP, .compareOp = VK_COMPARE_OP_ALWAYS, .compareMask = 0xff, .writeMask = 0xff, .reference = 0xa5};
  VkPipelineDepthStencilStateCreateInfo dz = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = testOn, .depthWriteEnable = useDepth && writeDepth, .depthCompareOp = op, .stencilTestEnable = stencil, .front = sop, .back = sop};
  VkPipelineColorBlendAttachmentState cb = {.colorWriteMask = 15};
  VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &cb};
  VkPipelineRenderingCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = hasColor ? 1 : 0, .pColorAttachmentFormats = hasColor ? &cf : 0, .depthAttachmentFormat = useDepth ? zf[fmt] : VK_FORMAT_UNDEFINED, .stencilAttachmentFormat = (useDepth && fmt) ? zf[fmt] : VK_FORMAT_UNDEFINED};
  VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &pi, .stageCount = 2, .pStages = ss, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &dz, .pColorBlendState = hasColor ? &bl : 0, .layout = pl};
  VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe)); return pipe;
}
static int rects[64][4], nrects;
static void buildRects(void) {
  nrects = 0;
  if (nodraw) return;
  if (full) { memcpy(rects[0], (int[]){0, 0, (int)W, (int)H}, sizeof rects[0]); nrects = 1; return; }
  for (int i = 0; i < 8; i++) {
    int x = rnd(W), y = rnd(H), w = W > 200 ? 1 + rnd(200) : 1 + rnd(40), h = H > 200 ? 1 + rnd(200) : 1 + rnd(40);
    rects[nrects][0] = x; rects[nrects][1] = y;
    rects[nrects][2] = x + w < (int)W ? x + w : W; rects[nrects][3] = y + h < (int)H ? y + h : H; nrects++;
  }
  int x = rnd(W > 10 ? W - 5 : 1), y = rnd(H > 6 ? H - 3 : 1);
  rects[nrects][0] = x; rects[nrects][1] = y; rects[nrects][2] = x + 5 < (int)W ? x + 5 : W; rects[nrects][3] = y + 3 < (int)H ? y + 3 : H; nrects++;
}
static uint8_t *touchedMask(void) {
  static uint8_t *m;
  if (!m) m = malloc((size_t)W * H);
  memset(m, 0, (size_t)W * H);
  VkRect2D ar = area();
  for (int i = 0; i < nrects; i++) {
    int x0 = rects[i][0] > (int)ar.offset.x ? rects[i][0] : (int)ar.offset.x;
    int y0 = rects[i][1] > (int)ar.offset.y ? rects[i][1] : (int)ar.offset.y;
    int x1 = rects[i][2] < (int)ar.offset.x + (int)ar.extent.width ? rects[i][2] : (int)ar.offset.x + (int)ar.extent.width;
    int y1 = rects[i][3] < (int)ar.offset.y + (int)ar.extent.height ? rects[i][3] : (int)ar.offset.y + (int)ar.extent.height;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) m[y * W + x] = 1;
  }
  return m;
}
static void copyAspect(VkImage img, VkImageAspectFlags aspect, uint32_t layer, VkBuffer b, uint64_t off) {
  VkBufferImageCopy cr = {.bufferOffset = off, .bufferRowLength = 0, .bufferImageHeight = 0, .imageSubresource = {aspect, 0, layer, 1}, .imageOffset = {0, 0, 0}, .imageExtent = {W, H, 1}};
  vkCmdCopyImageToBuffer(cmd, img, VK_IMAGE_LAYOUT_GENERAL, b, 1, &cr);
}
static void maskD24(void) {
  if (fmt != 2) return;
  for (uint32_t i = 0; i < W * H * layers; i++) { uint32_t v; memcpy(&v, px + (size_t)i * 4, 4); v &= 0x00ffffffu; memcpy(px + (size_t)i * 4, &v, 4); }
}
static VkImageView cView(void) { return layers > 1 ? ivCArr : ivC; }
static VkImageView zView(void) { return layers > 1 ? ivZArr : ivZ0; }
static void fillPass(uint8_t *beforeD, uint8_t *beforeS, uint8_t *beforeC) {
  beginCmd(); passBarriersMain();
  VkRenderingAttachmentInfo at[3] = {0};
  VkRenderingAttachmentInfo *pa = NULL;
  if (hasColor) { at[0] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = cView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = {{{0.1f, 0.2f, 0.3f, 1}}}}; pa = at; }
  at[1] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = zView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
  at[1].clearValue.depthStencil.depth = 1;
  if (fmt) { at[2] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = zView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; at[2].clearValue.depthStencil.stencil = 0; }
  VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = fullArea(), .layerCount = layers, .colorAttachmentCount = hasColor ? 1 : 0, .pColorAttachments = pa, .pDepthAttachment = &at[1], .pStencilAttachment = fmt ? &at[2] : NULL};
  vkCmdBeginRendering(cmd, &ri); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeFill);
  float g[3][4] = {{-1, -1, 0.6f, 1}, {3, -1, 0.95f, 1}, {-1, 3, 0.75f, 1}};
  float col[4] = {0.2f, 0.4f, 0.6f, 1};
  drawCorners(cmd, g, 3, col);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipePattern);
  drawPattern(cmd);
  vkCmdEndRendering(cmd);
  copyBarriersMain();
  for (uint32_t l = 0; l < layers; l++) {
    copyAspect(imZ, VK_IMAGE_ASPECT_DEPTH_BIT, l, buf, (uint64_t)l * W * H * 4);
    if (fmt) copyAspect(imZ, VK_IMAGE_ASPECT_STENCIL_BIT, l, bufS, (uint64_t)l * W * H);
    if (hasColor) copyAspect(imC, VK_IMAGE_ASPECT_COLOR_BIT, l, bufC, (uint64_t)l * W * H * 4);
  }
  hostBarrier();
  CHECK(vkEndCommandBuffer(cmd)); runCmd();
  maskD24();
  memcpy(beforeD, px, (size_t)layers * W * H * 4);
  if (fmt) memcpy(beforeS, pxS, (size_t)layers * W * H);
  if (hasColor) memcpy(beforeC, pxC, (size_t)layers * W * H * 4);
  if (layers > 1) {
    /* second fill pass over layer 1 alone, so it holds gradient+pattern
       too (the layerCount>1 pass above only draws into layer 0) */
    beginCmd(); passBarriersMain();
    VkRenderingAttachmentInfo at1[3] = {0};
    VkRenderingAttachmentInfo *pa1 = NULL;
    if (hasColor) { at1[0] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivC1, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = {{{0.1f, 0.2f, 0.3f, 1}}}}; pa1 = at1; }
    at1[1] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivZ1, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    at1[1].clearValue.depthStencil.depth = 1;
    if (fmt) { at1[2] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivZ1, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; at1[2].clearValue.depthStencil.stencil = 0; }
    VkRenderingInfo ri1 = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = fullArea(), .layerCount = 1, .colorAttachmentCount = hasColor ? 1 : 0, .pColorAttachments = pa1, .pDepthAttachment = &at1[1], .pStencilAttachment = fmt ? &at1[2] : NULL};
    vkCmdBeginRendering(cmd, &ri1); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeFill);
    float g1[3][4] = {{-1, -1, 0.6f, 1}, {3, -1, 0.95f, 1}, {-1, 3, 0.75f, 1}};
    float col1[4] = {0.2f, 0.4f, 0.6f, 1};
    drawCorners(cmd, g1, 3, col1);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipePattern);
    drawPattern(cmd);
    vkCmdEndRendering(cmd);
    copyBarriersMain();
    copyAspect(imZ, VK_IMAGE_ASPECT_DEPTH_BIT, 1, buf, (uint64_t)W * H * 4);
    if (fmt) copyAspect(imZ, VK_IMAGE_ASPECT_STENCIL_BIT, 1, bufS, (uint64_t)W * H);
    if (hasColor) copyAspect(imC, VK_IMAGE_ASPECT_COLOR_BIT, 1, bufC, (uint64_t)W * H * 4);
    hostBarrier();
    CHECK(vkEndCommandBuffer(cmd)); runCmd();
    maskD24();
    memcpy(beforeD + (size_t)W * H * 4, px + (size_t)W * H * 4, (size_t)W * H * 4);
    if (fmt) memcpy(beforeS + (size_t)W * H, pxS + (size_t)W * H, (size_t)W * H);
    if (hasColor) memcpy(beforeC + (size_t)W * H * 4, pxC + (size_t)W * H * 4, (size_t)W * H * 4);
  }
}
static void testPass(float zq, uint8_t *afterD, uint8_t *afterS, uint8_t *afterC) {
  beginCmd(); passBarriersMain();
  VkRenderingAttachmentInfo at[3] = {0};
  VkRenderingAttachmentInfo *pa = NULL;
  VkRect2D ar = area();
  if (hasColor) { at[0] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = cView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = envi("CLOAD", 0) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = {{{0.4f, 0.5f, 0.6f, 1}}}}; pa = at; }
  at[1] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = zView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = envi("ZCLEAR", 0) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
  at[1].clearValue.depthStencil.depth = 0.75f;
  if (fmt) { at[2] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = zView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = envi("SLOADCLEAR", 0) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; at[2].clearValue.depthStencil.stencil = 0x5a; }
  VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .flags = secondary ? VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT : 0, .renderArea = ar, .layerCount = layers, .colorAttachmentCount = hasColor ? 1 : 0, .pColorAttachments = pa, .pDepthAttachment = &at[1], .pStencilAttachment = fmt ? &at[2] : NULL};
  float col[4] = {0.8f, 0.4f, 0.2f, 1}; /* exact in 8 bits */
  vkCmdBeginRendering(cmd, &ri);
  if (secondary) {
    static const VkFormat cf = VK_FORMAT_R8G8B8A8_UNORM;
    VkCommandBufferInheritanceRenderingInfo ih = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO, .colorAttachmentCount = hasColor ? 1 : 0, .pColorAttachmentFormats = hasColor ? &cf : NULL, .depthAttachmentFormat = zf[fmt], .stencilAttachmentFormat = fmt ? zf[fmt] : VK_FORMAT_UNDEFINED, .rasterizationSamples = samples};
    VkCommandBufferInheritanceInfo inh = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, .pNext = &ih};
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT, .pInheritanceInfo = &inh};
    CHECK(vkResetCommandBuffer(sec, 0)); CHECK(vkBeginCommandBuffer(sec, &bi));
    vkCmdBindPipeline(sec, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeDraw);
    for (int i = 0; i < nrects; i++) {
      int x0 = rects[i][0] > (int)ar.offset.x ? rects[i][0] : (int)ar.offset.x;
      int y0 = rects[i][1] > (int)ar.offset.y ? rects[i][1] : (int)ar.offset.y;
      int x1 = rects[i][2] < (int)ar.offset.x + (int)ar.extent.width ? rects[i][2] : (int)ar.offset.x + (int)ar.extent.width;
      int y1 = rects[i][3] < (int)ar.offset.y + (int)ar.extent.height ? rects[i][3] : (int)ar.offset.y + (int)ar.extent.height;
      if (x1 > x0 && y1 > y0) drawRect(sec, x0, y0, x1, y1, zq, col);
    }
    CHECK(vkEndCommandBuffer(sec));
    vkCmdExecuteCommands(cmd, 1, &sec);
  } else {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeDraw);
    for (int i = 0; i < nrects; i++) {
      int x0 = rects[i][0] > (int)ar.offset.x ? rects[i][0] : (int)ar.offset.x;
      int y0 = rects[i][1] > (int)ar.offset.y ? rects[i][1] : (int)ar.offset.y;
      int x1 = rects[i][2] < (int)ar.offset.x + (int)ar.extent.width ? rects[i][2] : (int)ar.offset.x + (int)ar.extent.width;
      int y1 = rects[i][3] < (int)ar.offset.y + (int)ar.extent.height ? rects[i][3] : (int)ar.offset.y + (int)ar.extent.height;
      if (x1 > x0 && y1 > y0) drawRect(cmd, x0, y0, x1, y1, zq, col);
    }
  }
  vkCmdEndRendering(cmd);
  copyBarriersMain();
  for (uint32_t l = 0; l < layers; l++) {
    copyAspect(imZ, VK_IMAGE_ASPECT_DEPTH_BIT, l, buf, (uint64_t)l * W * H * 4);
    if (fmt) copyAspect(imZ, VK_IMAGE_ASPECT_STENCIL_BIT, l, bufS, (uint64_t)l * W * H);
    if (hasColor) copyAspect(imC, VK_IMAGE_ASPECT_COLOR_BIT, l, bufC, (uint64_t)l * W * H * 4);
  }
  hostBarrier();
  CHECK(vkEndCommandBuffer(cmd)); runCmd();
  maskD24();
  memcpy(afterD, px, (size_t)layers * W * H * 4);
  if (fmt) memcpy(afterS, pxS, (size_t)layers * W * H);
  if (hasColor) memcpy(afterC, pxC, (size_t)layers * W * H * 4);
}
static int cmpFloat(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
static VkImage mkImage(VkFormat format, uint32_t nLayers, VkSampleCountFlagBits smp, VkImageUsageFlags usage) {
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = format, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = nLayers, .samples = smp, .usage = usage};
  VkImage img; CHECK(vkCreateImage(d, &ci, 0, &img)); VkMemoryRequirements mr; vkGetImageMemoryRequirements(d, img, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)}; VkDeviceMemory m; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, img, m, 0)); return img;
}
static VkImageView mkView(VkImage img, VkImageAspectFlags aspect, VkImageViewType type, uint32_t base, uint32_t count) {
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = img, .viewType = type, .format = aspect == VK_IMAGE_ASPECT_COLOR_BIT ? VK_FORMAT_R8G8B8A8_UNORM : zf[fmt], .subresourceRange = {aspect, 0, 1, base, count}};
  VkImageView v; CHECK(vkCreateImageView(d, &vi, 0, &v)); return v;
}
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  if (c < 2) { puts("usage: zsloadtest <driver .so> [WxH]"); return 1; }
  if (c > 2) { unsigned w, h; if (sscanf(a[2], "%ux%u", &w, &h) == 2) { W = w; H = h; } }
  round_ = 0;
  fmt = envi("FMT", 0); hasColor = !envi("NOCOLOR", 0); partial = envi("PARTIAL", 0);
  nodraw = envi("NODRAW", 0); full = envi("FULL", 0); secondary = envi("SECONDARY", 0);
  timeMode = envi("TIME", 0); layers = envi("LAYERS", 1); samples = envi("SAMPLES", 1);
  if (samples == 4) { layers = 1; fmt = 0; }
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties xmp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &xmp); memcpy(&mp, &xmp, sizeof mp);
  VkPhysicalDeviceProperties props; ((PFN_vkGetPhysicalDeviceProperties)gi(in, "vkGetPhysicalDeviceProperties"))(p, &props); timestampPeriod = props.limits.timestampPeriod;
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
#define L(x) x = (PFN_##x)gd(d, #x)
  L(vkGetDeviceQueue); L(vkCreateImage); L(vkGetImageMemoryRequirements); L(vkAllocateMemory);
  L(vkBindImageMemory); L(vkBindBufferMemory); L(vkCreateImageView); L(vkCreateBuffer); L(vkGetBufferMemoryRequirements);
  L(vkMapMemory); L(vkCreateShaderModule); L(vkCreatePipelineLayout); L(vkCreateGraphicsPipelines);
  L(vkCreateCommandPool); L(vkAllocateCommandBuffers); L(vkBeginCommandBuffer); L(vkEndCommandBuffer);
  L(vkResetCommandBuffer); L(vkCmdPipelineBarrier); L(vkCmdBeginRendering); L(vkCmdEndRendering);
  L(vkCmdBindPipeline); L(vkCmdPushConstants); L(vkCmdDraw); L(vkCmdCopyImageToBuffer); L(vkCmdExecuteCommands);
  L(vkQueueSubmit); L(vkCreateFence); L(vkWaitForFences); L(vkResetFences);
  L(vkCreateQueryPool); L(vkCmdResetQueryPool); L(vkCmdWriteTimestamp); L(vkCmdCopyQueryPoolResults);
#undef L
  vkGetDeviceQueue(d, 0, 0, &q);
  if (hasColor) { imC = mkImage(VK_FORMAT_R8G8B8A8_UNORM, layers, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); ivC = mkView(imC, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D, 0, 1); }
  imZ = mkImage(zf[fmt], layers, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  ivZ0 = mkView(imZ, zAspect(), VK_IMAGE_VIEW_TYPE_2D, 0, 1);
  if (layers > 1) { ivZArr = mkView(imZ, zAspect(), VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, layers); ivZ1 = mkView(imZ, zAspect(), VK_IMAGE_VIEW_TYPE_2D, 1, 1); if (hasColor) { ivCArr = mkView(imC, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, layers); ivC1 = mkView(imC, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D, 1, 1); } }
  for (int i = 0; i < 3; i++) {
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (uint64_t)W * H * 4 * layers, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer *bp = i == 0 ? &buf : i == 1 ? &bufS : &bufC; CHECK(vkCreateBuffer(d, &bc, 0, bp)); VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, *bp, &mr);
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 6)}; VkDeviceMemory m; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, *bp, m, 0));
    uint8_t *mm; CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&mm)); if (i == 0) px = mm; else if (i == 1) pxS = mm; else pxC = mm;
  }
  VkShaderModule sm[2]; for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof fs : sizeof vs, .pCode = i ? fs : vs}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT, 0, 112}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkRect2D fa = fullArea(), ar0 = area();
  pipeFill = mkPipe(sm, 1, VK_COMPARE_OP_ALWAYS, 0, 1, 1, 1, fa);
  pipePattern = mkPipe(sm, 1, VK_COMPARE_OP_ALWAYS, 0, 1, 0, 1, fa);
  pipeFillMs = mkPipe(sm, 1, VK_COMPARE_OP_ALWAYS, 0, 1, 1, 4, fa);
  pipeDraw = mkPipe(sm, 1, (envi("ZTEST", 0) && !fmt) ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_ALWAYS, envi("STENCIL", 0), 1, 1, 1, ar0);
  pipeDrawMs = mkPipe(sm, 1, (envi("ZTEST", 0) && !fmt) ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_ALWAYS, 0, 1, 1, 4, ar0);
  pipeNoDepth = mkPipe(sm, 0, VK_COMPARE_OP_ALWAYS, 0, 0, 0, 1, ar0);
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca, &cmd));
  VkCommandBufferAllocateInfo ca2 = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .level = VK_COMMAND_BUFFER_LEVEL_SECONDARY, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca2, &sec));
  VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT}; CHECK(vkCreateFence(d, &fi, 0, &fe));
  /* UNDEFINED -> GENERAL exactly once, for every image used below. */
  beginCmd();
  transitionImage(imZ, zAspect(), layers);
  if (hasColor) transitionImage(imC, VK_IMAGE_ASPECT_COLOR_BIT, layers);
  CHECK(vkEndCommandBuffer(cmd)); runCmd();
  size_t bytes = (size_t)layers * W * H * 4;
  uint8_t *beforeD = malloc(bytes), *afterD = malloc(bytes), *beforeS = malloc(bytes), *afterS = malloc(bytes), *beforeC = malloc(bytes), *afterC = malloc(bytes);
  if (timeMode) {
    VkQueryPool qp; VkQueryPoolCreateInfo qc = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2}; CHECK(vkCreateQueryPool(d, &qc, 0, &qp));
    fillPass(beforeD, beforeS, beforeC);
    float times[30];
    for (int it = 0; it < 30; it++) {
      beginCmd(); passBarriersMain();
      vkCmdResetQueryPool(cmd, qp, 0, 2);
      vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 0);
      VkRenderingAttachmentInfo at[2] = {0};
      VkRenderingAttachmentInfo *pa = NULL;
      if (hasColor) { at[0] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = cView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = envi("CLOAD", 0) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = {{{0.4f, 0.5f, 0.6f, 1}}}}; pa = at; }
      int useDepthPipe = envi("DEPTH", 1) != 0;
      VkRenderingAttachmentInfo *dz2 = NULL;
      if (useDepthPipe) { at[1] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = zView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; dz2 = &at[1]; }
      VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area(), .layerCount = layers, .colorAttachmentCount = hasColor ? 1 : 0, .pColorAttachments = pa, .pDepthAttachment = dz2};
      vkCmdBeginRendering(cmd, &ri);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, useDepthPipe ? pipeDraw : pipeNoDepth);
      float col[4] = {0.8f, 0.4f, 0.2f, 1}; /* exact in 8 bits */
      drawRect(cmd, 0, 0, 64, 64, 0.25f, col);
      vkCmdEndRendering(cmd);
      vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 1);
      vkCmdCopyQueryPoolResults(cmd, qp, 0, 2, buf, 0, 8, VK_QUERY_RESULT_64_BIT);
      hostBarrier();
      CHECK(vkEndCommandBuffer(cmd)); runCmd();
      uint64_t v[2]; memcpy(v, px, 16);
      times[it] = (float)(v[1] - v[0]) * timestampPeriod / 1000.0f;
    }
    qsort(times, 30, sizeof(float), cmpFloat);
    printf("med=%.2f us (30 runs, min %.2f max %.2f)\nOK\n", times[15], times[0], times[29]);
    _exit(0);
  }
  if (samples == 4) {
    /* MSAA: fill single-sample resolve images, MSAA pass LOADs and resolves
       back into them (colour AVERAGE, depth SAMPLE_ZERO). */
    imCms = mkImage(VK_FORMAT_R8G8B8A8_UNORM, 1, VK_SAMPLE_COUNT_4_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    imZms = mkImage(VK_FORMAT_D32_SFLOAT, 1, VK_SAMPLE_COUNT_4_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    imCres = mkImage(VK_FORMAT_R8G8B8A8_UNORM, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    imZres = mkImage(VK_FORMAT_D32_SFLOAT, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    ivCms = mkView(imCms, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D, 0, 1);
    ivZms = mkView(imZms, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_VIEW_TYPE_2D, 0, 1);
    ivCres = mkView(imCres, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D, 0, 1);
    ivZres = mkView(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_VIEW_TYPE_2D, 0, 1);
    beginCmd();
    transitionImage(imCms, VK_IMAGE_ASPECT_COLOR_BIT, 1); transitionImage(imZms, VK_IMAGE_ASPECT_DEPTH_BIT, 1);
    transitionImage(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 1); transitionImage(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 1);
    CHECK(vkEndCommandBuffer(cmd)); runCmd();
    int rounds = envi("ROUNDS", 120), wrong = 0;
    long zpass = 0, zfail = 0;
    for (round_ = 0; round_ < rounds; round_++) {
      buildRects();
      float zq = envi("ZTEST", 0) ? 0.72f : (round_ % 2 ? 0.5f : 0.25f);
      uint32_t ezq; memcpy(&ezq, &zq, 4);
      uint8_t *touched = touchedMask();
      /* setup: the same 32x16 cells (constant depth+colour per cell, all
         4 samples equal) into the single-sample and the 4x images */
      static const float pal[4][4] = {{0.9f, 0.1f, 0.2f, 1}, {0.1f, 0.9f, 0.3f, 1}, {0.2f, 0.3f, 0.9f, 1}, {0.8f, 0.8f, 0.15f, 1}};
      for (int which = 0; which < 2; which++) {
        beginCmd();
        passBarrier(which ? imZms : imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 1);
        passBarrier(which ? imCms : imCres, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        VkRenderingAttachmentInfo fat[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = which ? ivCms : ivCres, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = which ? ivZms : ivZres, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}};
        fat[1].clearValue.depthStencil.depth = 1;
        VkRenderingInfo fri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = fullArea(), .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &fat[0], .pDepthAttachment = &fat[1]};
        vkCmdBeginRendering(cmd, &fri); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, which ? pipeFillMs : pipeFill);
        int n = 0;
        for (uint32_t y = 0; y < H; y += 16) for (uint32_t x = 0; x < W; x += 32, n++) {
          int x1 = x + 32 < W ? (int)x + 32 : (int)W, y1 = y + 16 < H ? (int)y + 16 : (int)H;
          drawRect(cmd, (int)x, (int)y, x1, y1, 0.55f + (n % 360) * 0.001f, pal[n % 4]);
        }
        vkCmdEndRendering(cmd);
        CHECK(vkEndCommandBuffer(cmd)); runCmd();
      }
      /* reference: copy of the single-sample images */
      beginCmd();
      copyBarrier(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 1); copyBarrier(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 1);
      copyAspect(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 0, buf, 0);
      copyAspect(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 0, bufC, 0);
      hostBarrier();
      CHECK(vkEndCommandBuffer(cmd)); runCmd();
      memcpy(beforeD, px, (size_t)W * H * 4); memcpy(beforeC, pxC, (size_t)W * H * 4);
      /* garbage-clear the single-sample resolve targets to other values */
      beginCmd();
      passBarrier(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 1); passBarrier(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 1);
      VkRenderingAttachmentInfo gat[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivCres, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = {{{0.13f, 0.87f, 0.42f, 1}}}}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivZres, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}};
      gat[1].clearValue.depthStencil.depth = 0.33f;
      VkRenderingInfo gri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = fullArea(), .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &gat[0], .pDepthAttachment = &gat[1]};
      vkCmdBeginRendering(cmd, &gri);
      vkCmdEndRendering(cmd);
      CHECK(vkEndCommandBuffer(cmd)); runCmd();
      /* MSAA test pass: LOAD the 4x contents, resolve into the (garbage)
         single-sample images. With ZSTORE=1 the pass runs twice and the
         4x depth is stored too, so a bad store shows in round two. */
      for (int rep = 0; rep < (envi("ZSTORE", 0) ? 2 : 1); rep++) {
      beginCmd();
      passBarrier(imZms, VK_IMAGE_ASPECT_DEPTH_BIT, 1); passBarrier(imCms, VK_IMAGE_ASPECT_COLOR_BIT, 1);
      passBarrier(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 1); passBarrier(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 1);
      VkRenderingAttachmentInfo mat[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivCms, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT, .resolveImageView = ivCres, .resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = ivZms, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = envi("ZSTORE", 0) ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE, .resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT, .resolveImageView = ivZres, .resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL}};
      VkRenderingInfo mri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area(), .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &mat[0], .pDepthAttachment = &mat[1]};
      float col[4] = {0.8f, 0.4f, 0.2f, 1}; /* exact in 8 bits */
      vkCmdBeginRendering(cmd, &mri); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeDrawMs);
      VkRect2D ar = area();
      for (int i = 0; i < nrects; i++) {
        int x0 = rects[i][0] > (int)ar.offset.x ? rects[i][0] : (int)ar.offset.x;
        int y0 = rects[i][1] > (int)ar.offset.y ? rects[i][1] : (int)ar.offset.y;
        int x1 = rects[i][2] < (int)ar.offset.x + (int)ar.extent.width ? rects[i][2] : (int)ar.offset.x + (int)ar.extent.width;
        int y1 = rects[i][3] < (int)ar.offset.y + (int)ar.extent.height ? rects[i][3] : (int)ar.offset.y + (int)ar.extent.height;
        if (x1 > x0 && y1 > y0) drawRect(cmd, x0, y0, x1, y1, zq, col);
      }
      vkCmdEndRendering(cmd);
      copyBarrier(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 1); copyBarrier(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 1);
      copyAspect(imZres, VK_IMAGE_ASPECT_DEPTH_BIT, 0, buf, 0);
      copyAspect(imCres, VK_IMAGE_ASPECT_COLOR_BIT, 0, bufC, 0);
      hostBarrier();
      CHECK(vkEndCommandBuffer(cmd)); runCmd();
      memcpy(afterD, px, (size_t)W * H * 4); memcpy(afterC, pxC, (size_t)W * H * 4);
      uint32_t drawCol = (255u << 24) | ((uint32_t)(0.2f * 255 + 0.5f) << 16) | ((uint32_t)(0.4f * 255 + 0.5f) << 8) | (uint32_t)(0.8f * 255 + 0.5f);
      uint32_t outC = 0, outZ; int haveO = 0; { float gz = 0.33f; memcpy(&outZ, &gz, 4); }
      int bad = 0, badC = 0;
      for (uint32_t i = 0; i < W * H; i++) {
        uint32_t av, bv; memcpy(&av, afterD + (size_t)i * 4, 4); memcpy(&bv, beforeD + (size_t)i * 4, 4);
        /* outside the render area the resolve targets keep their old values */
        if ((int)(i % W) < ar.offset.x || (int)(i / W) < ar.offset.y || i % W >= ar.offset.x + ar.extent.width || i / W >= ar.offset.y + ar.extent.height) {
          uint32_t oc; memcpy(&oc, afterC + (size_t)i * 4, 4);
          if (!haveO) { outC = oc; haveO = 1; }
          if (av != outZ) { if (bad < 6) printf("round %d pixel %u,%u outside depth: got %08x want %08x\n", round_, i % W, i / W, av, outZ); bad++; }
          if (oc != outC) { if (badC < 6 || i % W == 40) printf("round %d pixel %u,%u outside colour: got %08x want %08x\n", round_, i % W, i / W, oc, outC); badC++; }
          continue;
        }
        int eff = touched[i];
        if (eff && envi("ZTEST", 0)) { float bf; memcpy(&bf, &bv, 4); if (zq < bf) { if (!rep) zpass++; } else if (!rep) zfail++; eff = zq < bf; }
        if (eff) { if (av != ezq) { if (bad < 4) printf("round %d pixel %u,%u msaa touched depth: got %08x want %08x\n", round_, i % W, i / W, av, ezq); bad++; } }
        else if (av != bv) { if (bad < 4) printf("round %d pixel %u,%u msaa untouched depth: got %08x want %08x\n", round_, i % W, i / W, av, bv); bad++; }
        uint32_t ac, bc2; memcpy(&ac, afterC + (size_t)i * 4, 4); memcpy(&bc2, beforeC + (size_t)i * 4, 4);
        if (eff) { if (ac != drawCol) { if (badC < 4) printf("round %d pixel %u,%u msaa touched colour: got %08x want %08x\n", round_, i % W, i / W, ac, drawCol); badC++; } }
        else if (ac != bc2) { if (badC < 4) printf("round %d pixel %u,%u msaa untouched colour: got %08x want %08x\n", round_, i % W, i / W, ac, bc2); badC++; }
      }
      if (bad) { printf("round %d rep %d: %d wrong resolved depth pixels\n", round_, rep, bad); wrong++; }
      if (badC) { printf("round %d rep %d: %d wrong resolved colour pixels\n", round_, rep, badC); wrong++; }
      }
    }
    if (envi("ZTEST", 0) && (!zpass || !zfail)) { printf("ZTEST outcomes missing: pass %ld fail %ld\nFAIL\n", zpass, zfail); wrong++; }
    printf("%d msaa rounds, %s\n%s\n", rounds, wrong ? "mismatches" : "all pixels exact", wrong ? "FAIL" : "OK");
    _exit(wrong != 0);
  }
  int rounds = envi("ROUNDS", 120), wrong = 0;
  long zpass = 0, zfail = 0;
  uint32_t drawCol = (255u << 24) | ((uint32_t)(0.2f * 255 + 0.5f) << 16) | ((uint32_t)(0.4f * 255 + 0.5f) << 8) | (uint32_t)(0.8f * 255 + 0.5f);
  for (round_ = 0; round_ < rounds; round_++) {
    buildRects();
    float zq = envi("ZTEST", 0) && !fmt ? 0.72f : (round_ % 2 ? 0.5f : 0.25f);
    uint32_t ezq; memcpy(&ezq, &zq, 4);
    uint8_t *touched = touchedMask();
    VkRect2D ar = area();
    fillPass(beforeD, beforeS, beforeC);
    testPass(zq, afterD, afterS, afterC);
    uint32_t b0, b1; memcpy(&b0, beforeD, 4); memcpy(&b1, beforeD + (size_t)(W * H - 1) * 4, 4);
    if (b0 == b1 && W * H > 1) { printf("round %d: gradient fill gave constant depth %08x\nFAIL\n", round_, b0); return 1; }
    for (uint32_t layer = 0; layer < layers; layer++) {
      size_t base = (size_t)layer * W * H * 4;
      uint32_t touchElem = 0; int haveT = 0, haveC = 0, bad = 0, badC = 0, badS = 0;
      uint32_t constElemD = 0; uint8_t touchSE = 0; int haveTS = 0;
      int checkColour = hasColor && !envi("CLOAD", 0);
      for (uint32_t i = 0; i < W * H; i++) {
        size_t off = base + (size_t)i * 4;
        uint32_t av; memcpy(&av, afterD + off, 4);
        uint32_t bv; memcpy(&bv, beforeD + off, 4);
        int x = (int)(i % W), y = (int)(i / W);
        int inArea = x >= (int)ar.offset.x && y >= (int)ar.offset.y && x < (int)ar.offset.x + (int)ar.extent.width && y < (int)ar.offset.y + (int)ar.extent.height;
        int eff = (layer == 0) && touched[i];
        if (eff && envi("ZTEST", 0) && !fmt) { float bf; memcpy(&bf, &bv, 4); if (zq < bf) zpass++; else zfail++; eff = zq < bf; }
        if (eff) {
          if (!fmt) { if (av != ezq) { if (bad < 4) printf("round %d layer %u pixel %d,%d touched: got %08x want %08x\n", round_, layer, x, y, av, ezq); bad++; } }
          else { if (!haveT) { touchElem = av; haveT = 1; } else if (av != touchElem) { if (bad < 4) printf("round %d layer %u pixel %d,%d touched: got %08x want %08x\n", round_, layer, x, y, av, touchElem); bad++; } }
        } else if (envi("ZCLEAR", 0) && inArea) {
          if (!fmt) { float cz = 0.75f; uint32_t want; memcpy(&want, &cz, 4); if (av != want) { if (bad < 4) printf("round %d layer %u pixel %d,%d cleared: got %08x want %08x\n", round_, layer, x, y, av, want); bad++; } }
          else { if (!haveC) { constElemD = av; haveC = 1; } else if (av != constElemD) { if (bad < 4) printf("round %d layer %u pixel %d,%d cleared: got %08x want %08x\n", round_, layer, x, y, av, constElemD); bad++; } }
        } else if (av != bv) { if (bad < 4) printf("round %d layer %u pixel %d,%d untouched: got %08x want %08x\n", round_, layer, x, y, av, bv); bad++; }
        if (checkColour) {
          uint32_t ac, bc2; memcpy(&ac, afterC + off, 4); memcpy(&bc2, beforeC + off, 4);
          if (eff) { if (ac != drawCol) { if (badC < 4) printf("round %d layer %u pixel %d,%d colour touched: got %08x want %08x\n", round_, layer, x, y, ac, drawCol); badC++; } }
          else if (ac != bc2) { if (badC < 4) printf("round %d layer %u pixel %d,%d colour untouched: got %08x want %08x\n", round_, layer, x, y, ac, bc2); badC++; }
        }
      }
      /* stencil: touched (layer 0, STENCIL=1) = one replace value; untouched
         inside the area with SLOADCLEAR = one clear value; everything else
         (incl. outside the area) must equal the snapshot. */
      if (fmt && (envi("STENCIL", 0) || envi("SLOADCLEAR", 0))) {
        int haveCv = 0; uint8_t cv = 0;
        for (uint32_t i = 0; i < W * H; i++) {
          size_t off = (size_t)layer * W * H + i; /* stencil copies: 1 byte/pixel */
          int x = (int)(i % W), y = (int)(i / W);
          int inArea = x >= (int)ar.offset.x && y >= (int)ar.offset.y && x < (int)ar.offset.x + (int)ar.extent.width && y < (int)ar.offset.y + (int)ar.extent.height;
          int effS = (layer == 0) && touched[i] && envi("STENCIL", 0);
          uint8_t as = afterS[off], bs = beforeS[off];
          if (effS) { if (!haveTS) { touchSE = as; haveTS = 1; } else if (as != touchSE) badS++; }
          else if (envi("SLOADCLEAR", 0) && inArea) { if (!haveCv) { cv = as; haveCv = 1; } else if (as != cv) badS++; }
          else if (as != bs) badS++;
        }
      }
      if (bad) { printf("round %d layer %u: %d wrong depth pixels\n", round_, layer, bad); wrong++; }
      if (badC) { printf("round %d layer %u: %d wrong colour pixels\n", round_, layer, badC); wrong++; }
      if (badS) { printf("round %d layer %u: %d wrong stencil bytes\n", round_, layer, badS); wrong++; }
    }
  }
  if (envi("ZTEST", 0) && !fmt && (!zpass || !zfail)) { printf("ZTEST outcomes missing: pass %ld fail %ld\nFAIL\n", zpass, zfail); wrong++; }
  printf("%d rounds, %u layers, %s\n%s\n", rounds, layers, wrong ? "mismatches" : "all pixels exact", wrong ? "FAIL" : "OK");
  _exit(wrong != 0);
}
