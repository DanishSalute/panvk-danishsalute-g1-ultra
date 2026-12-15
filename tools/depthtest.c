// Draws random triangles on top of each other with random depth, stencil, blend and discard settings and prints a number for each picture.
// usage: depthtest <driver .so | libvulkan.so> [pictures] [first] [samples per pixel]      The output must be the same on every driver.
// With more than one sample per pixel, run it on the phone's own driver with SAVE=<file> and then on ours with REFERENCE=<file>.
// TIME=<layers> instead draws that many expensive full screen layers, the nearest one last, and prints the time. Only a driver that finds
// hidden pixels before shading them is fast there. For debugging, SHOW=1 lists the draws and LIMIT=<n> stops after n of them
// and DUMP=<file> saves the result.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 256, KINDS = 8, BLENDS = 4, MASKS = 4, DRAWS = 60 };
static int current = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (picture %d)\nFAIL\n", #x, r_, current); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/depthtest_vs.inc"
;
static const uint32_t plain[] =
#include "shaders/depthtest_plain.inc"
;
static const uint32_t pattern[] =
#include "shaders/depthtest_pattern.inc"
;
static const uint32_t holes[] =
#include "shaders/depthtest_holes.inc"
;
static const uint32_t depth[] =
#include "shaders/depthtest_depth.inc"
;
static const uint32_t early[] =
#include "shaders/depthtest_early.inc"
;
static const uint32_t mask[] =
#include "shaders/depthtest_mask.inc"
;
static const uint32_t slope[] =
#include "shaders/depthtest_slope.inc"
;
static const uint32_t alpha[] =
#include "shaders/depthtest_alpha.inc"
;
static const struct { const uint32_t *code; size_t size; } frag[KINDS] = {{plain, sizeof plain}, {pattern, sizeof pattern}, {holes, sizeof holes}, {depth, sizeof depth}, {early, sizeof early}, {mask, sizeof mask}, {slope, sizeof slope}, {alpha, sizeof alpha}};
static uint32_t seed;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int count = c > 2 ? atoi(a[2]) : 100, first = c > 3 ? atoi(a[3]) : 1, samples = c > 4 ? atoi(a[4]) : 1, layers = getenv("TIME") ? atoi(getenv("TIME")) : 0, show = getenv("SHOW") != 0, limit = getenv("LIMIT") ? atoi(getenv("LIMIT")) : DRAWS;
  int side = layers ? 1024 : SIDE;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1}; VkPhysicalDeviceFeatures fe = {.independentBlend = 1, .occlusionQueryPrecise = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &fe}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements);
  F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers);
  F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw);
  F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCmdSetDepthTestEnable); F(vkCmdSetDepthWriteEnable); F(vkCmdSetDepthCompareOp); F(vkCmdSetStencilTestEnable);
  F(vkCmdSetStencilOp); F(vkCmdSetStencilReference); F(vkCmdSetStencilCompareMask); F(vkCmdSetStencilWriteMask); F(vkCmdSetCullMode);
  F(vkCreateQueryPool); F(vkCmdResetQueryPool); F(vkCmdBeginQuery); F(vkCmdEndQuery); F(vkGetQueryPoolResults);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m;
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  // Two colours and depth with stencil. With several samples per pixel also what they are averaged into.
  VkFormat fm[5] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}; VkImage im[5]; VkImageView iv[5]; int images = samples > 1 ? 5 : 3;
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  for (int i = 0; i < images; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {side, side, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = i < 3 ? samples : 1,
      .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (i == 2 ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    vkGetImageMemoryRequirements(d, im[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {i == 2 ? 6 : 1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  int bytes = side * side * 4; VkBuffer b; uint8_t *px; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  struct { float corner[3][4], colour[4]; uint32_t id, work; } push;
  VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc};
  VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));

  VkQueryPoolCreateInfo qc = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = 1}; VkQueryPool qp; CHECK(vkCreateQueryPool(d, &qc, 0, &qp));

  // Pipelines: the kind of pixel shader, blending, and which targets are written. What alpha-to-coverage does with one sample is up to the driver.
  static VkPipeline pipe[KINDS][BLENDS][MASKS]; VkShaderModule vm; VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof vs, .pCode = vs}; CHECK(vkCreateShaderModule(d, &si, 0, &vm));
  for (int k = 0; k < KINDS; k++) {
    VkShaderModule sm; si.codeSize = frag[k].size; si.pCode = frag[k].code; CHECK(vkCreateShaderModule(d, &si, 0, &sm));
    for (int bn = 0; bn < BLENDS; bn++) for (int w = 0; w < MASKS; w++) {
      VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vm, .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sm, .pName = "main"}};
      VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
      VkViewport vp = {0, 0, side, side, 0, 1}; VkRect2D sr = {{0, 0}, {side, side}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
      VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = samples, .alphaToCoverageEnable = k == 7 && samples > 1};
      VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
      VkPipelineColorBlendAttachmentState one = {.blendEnable = bn > 0, .srcColorBlendFactor = bn == 1 ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE, .dstColorBlendFactor = bn == 1 ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : bn == 2 ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ZERO,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO}; // 3: blending on, but the result is the new colour
      VkPipelineColorBlendAttachmentState at[2] = {one, one}; at[0].colorWriteMask = w == 1 ? 0 : 15; at[1].colorWriteMask = w == 2 ? 0 : w == 3 ? 5 : 15; if (w == 1) at[1].blendEnable = 0;
      VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 2, .pAttachments = at};
      VkDynamicState dy[] = {VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE, VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_CULL_MODE};
      VkPipelineDynamicStateCreateInfo dn = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = sizeof dy / sizeof *dy, .pDynamicStates = dy};
      VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 2, .pColorAttachmentFormats = fm, .depthAttachmentFormat = fm[2], .stencilAttachmentFormat = fm[2]};
      VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .pDynamicState = &dn, .layout = pl};
      CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[k][bn][w]));
    }
  }

  double best = 1e9; int wrong = 0; FILE *save = getenv("SAVE") ? fopen(getenv("SAVE"), "wb") : 0, *check = getenv("REFERENCE") ? fopen(getenv("REFERENCE"), "rb") : 0;
  for (current = first; current < first + count; current++) {
    seed = current * 2654435761u | 1; memset(px, 0, bytes * 4);
    CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
    VkImageMemoryBarrier ib[5]; VkRenderingAttachmentInfo ra[3];
    for (int i = 0; i < images; i++) ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[i], .subresourceRange = {i == 2 ? 6 : 1, 0, 1, 0, 1}};
    vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, images, ib);
    for (int i = 0; i < 3; i++) ra[i] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[i], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    if (samples > 1) for (int i = 0; i < 2; i++) { ra[i].resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT; ra[i].resolveImageView = iv[3 + i]; ra[i].resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL; }
    ra[2].clearValue.depthStencil = layers ? (VkClearDepthStencilValue){1, 0} : (VkClearDepthStencilValue){rnd(3) * 0.5f, rnd(3)};
    VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {side, side}}, .layerCount = 1, .colorAttachmentCount = 2, .pColorAttachments = ra, .pDepthAttachment = &ra[2], .pStencilAttachment = &ra[2]}; vkCmdResetQueryPool(cb, qp, 0, 1); vkCmdBeginRendering(cb, &rn); int from = rnd(DRAWS), to = from + rnd(DRAWS - from); // count the samples of these draws
    // VK_COMPARE_OP_NEVER is left out: the phone's own driver then changes the stencil of discarded pixels, which is wrong.
    // Most pictures use a few settings many times, as games do. The rest mix everything.
    int mix = rnd(4) == 0, kind = rnd(KINDS), op = 1 + rnd(7), blend = rnd(BLENDS), wm = rnd(MASKS), test = 1, write = 1, st = 0;
    for (int i = 0; i < (layers ? layers : limit); i++) {
      if (mix || rnd(5) == 0) { kind = rnd(KINDS); blend = rnd(2) ? 0 : rnd(BLENDS); wm = rnd(2) ? 0 : rnd(MASKS); test = rnd(6) != 0; write = rnd(4) != 0; st = rnd(4) == 0; op = rnd(2) ? (rnd(2) ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_LESS_OR_EQUAL) : 1 + rnd(7); }
      push.id = i + 1; push.work = 0; for (int k = 0; k < 4; k++) push.colour[k] = (rnd(255) + 1) / 255.0f;
      float z = rnd(1001) / 1000.0f; for (int v = 0; v < 3; v++) { push.corner[v][0] = rnd(4001) / 1000.0f - 2; push.corner[v][1] = rnd(4001) / 1000.0f - 2; push.corner[v][2] = rnd(2) ? z : rnd(1001) / 1000.0f; push.corner[v][3] = 1; }
      if (layers) { static const float big[3][2] = {{-1, -1}, {3, -1}, {-1, 3}}; for (int v = 0; v < 3; v++) { push.corner[v][0] = big[v][0]; push.corner[v][1] = big[v][1]; push.corner[v][2] = 1 - (i + 1.0f) / (layers + 1); }
        kind = getenv("KIND") ? atoi(getenv("KIND")) : 0; blend = wm = st = 0; test = write = 1; op = VK_COMPARE_OP_LESS; push.work = 60; }
      vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[kind][blend][wm]); vkCmdSetDepthTestEnable(cb, test); vkCmdSetDepthWriteEnable(cb, write); vkCmdSetDepthCompareOp(cb, op); vkCmdSetStencilTestEnable(cb, st);
      vkCmdSetStencilOp(cb, VK_STENCIL_FACE_FRONT_AND_BACK, rnd(8), rnd(8), rnd(8), rnd(8)); vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_AND_BACK, rnd(4)); vkCmdSetStencilCompareMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, 3); vkCmdSetStencilWriteMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, rnd(4));
      vkCmdSetCullMode(cb, rnd(8) || layers ? 0 : VK_CULL_MODE_BACK_BIT); vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push);
      if (i == from && !layers) vkCmdBeginQuery(cb, qp, 0, VK_QUERY_CONTROL_PRECISE_BIT); vkCmdDraw(cb, 3, 1, 0, 0); if ((i == to || (i == limit - 1 && i >= from && i < to)) && !layers) vkCmdEndQuery(cb, qp, 0);
      if (show) printf("  draw %d kind %d blend %d mask %d test %d write %d op %d stencil %d\n", i, kind, blend, wm, test, write, op, st);
    }
    vkCmdEndRendering(cb);
    for (int i = 0; i < images; i++) { ib[i].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; ib[i].oldLayout = VK_IMAGE_LAYOUT_GENERAL; } vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, images, ib);
    for (int i = 0; i < (samples > 1 ? 2 : 4); i++) { VkBufferImageCopy co = {.bufferOffset = bytes * i, .imageSubresource = {i < 2 ? 1 : i == 2 ? 2 : 4, 0, 0, 1}, .imageExtent = {side, side, 1}}; vkCmdCopyImageToBuffer(cb, im[samples > 1 ? 3 + i : i > 2 ? 2 : i], VK_IMAGE_LAYOUT_GENERAL, b, 1, &co); }
    VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
    CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; double t0 = now(); CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q)); double t = now() - t0; if (t < best) best = t;
    if (getenv("DUMP")) { FILE *f = fopen(getenv("DUMP"), "wb"); fwrite(px, 1, bytes * 4, f); fclose(f); }
    uint32_t hash[4]; for (int i = 0; i < 4; i++) { hash[i] = 2166136261u; for (int k = 0; k < bytes / 4; k++) hash[i] = (hash[i] ^ ((uint32_t *)px)[i * bytes / 4 + k]) * 16777619u; }
    uint64_t passed = 0; if (!layers && from < limit) CHECK(vkGetQueryPoolResults(d, qp, 0, 1, 8, &passed, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
    if (layers) continue;
    if (samples == 1) { printf("picture %04d %08x %08x %08x %08x samples %llu\n", current, hash[0], hash[1], hash[2], hash[3], (unsigned long long)passed); continue; }
    // Drivers round the average of several samples differently. Compare with a saved picture and allow for that.
    if (save) { fwrite(px, 1, bytes * 2, save); fwrite(&passed, 8, 1, save); continue; }
    static uint8_t want[SIDE * SIDE * 8]; uint64_t wanted; int off = 0; if (!check || fread(want, 1, bytes * 2, check) != bytes * 2 || fread(&wanted, 8, 1, check) != 1) { puts("nothing to compare with\nFAIL"); return 1; }
    for (int i = 0; i < bytes * 2; i++) off += abs(px[i] - want[i]) > 2; printf("picture %04d wrong values %d samples off by %lld\n", current, off, (long long)(passed - wanted)); wrong += off || passed != wanted;
  }
  if (layers) printf("%d hidden layers: best %.2f ms\n", layers, best);
  if (save) fclose(save); puts(wrong ? "FAIL" : "OK"); _exit(wrong != 0);
}
