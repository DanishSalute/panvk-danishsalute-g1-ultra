// Draws see-through triangles on top of each other and checks that no layer loses what is below it.
// usage: blendtest <driver .so | libvulkan.so> <scene> [pictures, 20] [times each, 5] [colour format: 0 RGBA8, 1 RGBA16F, 2 R11G11B10F]
// Run it on the phone's own driver with SAVE=<file> first, then on ours with REFERENCE=<file>. Every picture is drawn several times, because
// whether a pixel gets lost can depend on timing. DUMP=<file> keeps the first wrong picture.
// scene constants: one pipeline that multiplies what is below by the blend constants. Only the constants change between draws: 0, 0.5 or 1.
// scene refresh:   the same, but the pipeline is switched before every draw, so a driver has to set everything again.
// scene clouds:    solid triangles with depth, then many see-through layers with a depth test but no depth writes, as games draw a sky.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 1280, H = 720, DRAWS = 60 };
static int current = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (picture %d)\nFAIL\n", #x, r_, current); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/depthtest_vs.inc"
;
static const uint32_t fs[] =
#include "shaders/depthtest_plain.inc"
;
static uint32_t seed;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
static float small(uint32_t v, int mant) { int e = v >> mant & 31; float m = (float)(v & ((1 << mant) - 1)) / (1 << mant); return e == 31 ? 1e9f : e ? ldexpf(1 + m, e - 15) : ldexpf(m, -14); }
static void unpack(const uint8_t *p, int format, float *o) {
  if (format == 0) { for (int i = 0; i < 4; i++) o[i] = p[i] / 255.0f; }
  else if (format == 1) { const uint16_t *h = (const void *)p; for (int i = 0; i < 4; i++) o[i] = (h[i] >> 15 ? -1 : 1) * small(h[i] & 0x7fff, 10); }
  else { uint32_t v = *(const uint32_t *)p; o[0] = small(v & 2047, 6); o[1] = small(v >> 11 & 2047, 6); o[2] = small(v >> 22, 5); o[3] = 1; }
}

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); if (c < 3) { puts("usage: see the top of the source"); return 1; }
  int clouds = !strcmp(a[2], "clouds"), refresh = !strcmp(a[2], "refresh"), count = c > 3 ? atoi(a[3]) : 20, times = c > 4 ? atoi(a[4]) : 5, format = c > 5 ? atoi(a[5]) : 0;
  if (!clouds && !refresh && strcmp(a[2], "constants")) { puts("unknown scene"); return 1; }
  VkFormat fm[2] = {format == 0 ? VK_FORMAT_R8G8B8A8_UNORM : format == 1 ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_D32_SFLOAT}; int bpp = format == 1 ? 8 : 4; size_t bytes = (size_t)W * H * bpp;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements);
  F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers);
  F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw);
  F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCmdSetBlendConstants);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkImage im[2]; VkImageView iv[2];
  for (int i = 0; i < 2; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = i ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    vkGetImageMemoryRequirements(d, im[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {i ? 2 : 1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  VkBuffer b; uint8_t *px; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  struct { float corner[3][4], colour[4]; uint32_t id, work; } push;
  VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));

  // 0: solid with depth. 1: what is below times the blend constants. 2: ordinary see-through. 3: adds up. 4: like 1 but another pipeline for "refresh".
  VkShaderModule sm[2]; for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof fs : sizeof vs, .pCode = i ? fs : vs}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkPipeline pipe[5];
  for (int k = 0; k < 5; k++) {
    VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = sm[0], .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sm[1], .pName = "main"}};
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp = {0, 0, W, H, 0, 1}; VkRect2D sr = {{0, 0}, {W, H}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = clouds, .depthWriteEnable = clouds && k == 0, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
    int con = k == 1 || k == 4; VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15, .blendEnable = k > 0, .srcColorBlendFactor = k == 2 || k == 3 ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE, .dstColorBlendFactor = con ? VK_BLEND_FACTOR_CONSTANT_COLOR : k == 2 ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ONE,
      .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = con ? VK_BLEND_FACTOR_CONSTANT_ALPHA : VK_BLEND_FACTOR_ZERO};
    VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at}; VkDynamicState dy = VK_DYNAMIC_STATE_BLEND_CONSTANTS; VkPipelineDynamicStateCreateInfo dn = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 1, .pDynamicStates = &dy};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = fm, .depthAttachmentFormat = fm[1]};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .pDynamicState = &dn, .layout = pl};
    CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[k]));
  }

  FILE *save = getenv("SAVE") ? fopen(getenv("SAVE"), "wb") : 0, *check = getenv("REFERENCE") ? fopen(getenv("REFERENCE"), "rb") : 0; if (!save && !check) { puts("set SAVE or REFERENCE\nFAIL"); return 1; }
  uint8_t *want = malloc(bytes); int bad = 0, drawn = 0; long long worst = 0;
  for (current = 1; current <= count; current++) {
    if (check && fread(want, 1, bytes, check) != bytes) { puts("nothing to compare with\nFAIL"); return 1; }
    for (int t = 0; t < (save ? 1 : times); t++, drawn++) {
      seed = current * 2654435761u | 1; memset(px, 0, bytes);
      CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
      VkImageMemoryBarrier ib[2]; for (int i = 0; i < 2; i++) ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[i], .subresourceRange = {i ? 2 : 1, 0, 1, 0, 1}};
      vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 2, ib);
      VkRenderingAttachmentInfo ra[2]; for (int i = 0; i < 2; i++) ra[i] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[i], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = i ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE};
      ra[1].clearValue.depthStencil.depth = 1; VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {W, H}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = ra, .pDepthAttachment = &ra[1]}; vkCmdBeginRendering(cb, &rn);
      if (!clouds) vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[1]);
      for (int i = 0; i < DRAWS; i++) {
        int solid = clouds && i < 15, kind = solid ? 0 : rnd(4) ? 2 : 3; float z = solid ? 0.2f + rnd(700) / 1000.0f : 0.999f;
        push.id = i + 1; push.work = rnd(3) ? 0 : rnd(400); for (int k = 0; k < 4; k++) push.colour[k] = (rnd(200) + 1) / 400.0f;
        for (int v = 0; v < 3; v++) { push.corner[v][0] = rnd(4001) / 1000.0f - 2; push.corner[v][1] = rnd(4001) / 1000.0f - 2; push.corner[v][2] = z; push.corner[v][3] = 1; }
        if (clouds) vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[kind]);
        else { int r = rnd(5); float s = r == 0 ? 0 : r == 1 ? 1 : 0.5f; float cc[4] = {s, s, s, s}; if (refresh) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[0]); vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); vkCmdDraw(cb, 0, 1, 0, 0); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[i & 1 ? 1 : 4]); } vkCmdSetBlendConstants(cb, cc); }
        vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0);
      }
      vkCmdEndRendering(cb);
      ib[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; ib[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, ib);
      VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cb, im[0], VK_IMAGE_LAYOUT_GENERAL, b, 1, &co);
      VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
      CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
      if (save) { fwrite(px, 1, bytes, save); continue; }
      long long off = 0; if (memcmp(px, want, bytes)) for (int i = 0; i < W * H; i++) { float x[4], y[4]; unpack(px + i * bpp, format, x); unpack(want + i * bpp, format, y); int w = 0; for (int k = 0; k < 4; k++) w |= fabsf(x[k] - y[k]) > 0.02f + 0.03f * fabsf(y[k]); off += w; }
      if (off) { if (!bad && getenv("DUMP")) { FILE *f = fopen(getenv("DUMP"), "wb"); fwrite(px, 1, bytes, f); fwrite(want, 1, bytes, f); fclose(f); } bad++; if (off > worst) worst = off; }
    }
  }
  if (save) { fclose(save); printf("%s: %d pictures saved\n", a[2], count); _exit(0); }
  printf("%s, format %d: %d of %d pictures wrong, at most %lld of %d pixels\n%s\n", a[2], format, bad, drawn, worst, W * H, bad ? "FAIL" : "OK"); _exit(bad != 0);
}
