// Draws squares made by the tessellator, in many small draws or a few large ones, to see what a tessellated draw costs.
// usage: tesstest <driver .so | libvulkan.so> [frames] [scene]
// Each scene also has a twin without tessellation that draws the same squares. The number of drawn pixels must be the same on every driver.
// LEVEL=n replaces the tessellation level of every scene.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 1280, H = 720, SLOTS = 3 };
static const uint32_t vs[] =
#include "shaders/tesstest_vs.inc"
;
static const uint32_t plain[] =
#include "shaders/tesstest_plain.inc"
;
static const uint32_t tcs[] =
#include "shaders/tesstest_tcs.inc"
;
static const uint32_t tes[] =
#include "shaders/tesstest_tes.inc"
;
static const uint32_t fs[] =
#include "shaders/tesstest_fs.inc"
;
// draws per pass, patches per draw, tessellation level, share of patches with level 0 (-n: every nth patch has level 64), passes (full barriers between them), plain draws between
static const struct { const char *name; int draws, patches, level; float hidden; int passes, mix; } scene[] = {
  {"1 draw, 9600 patches", 1, 9600, 8, 0, 1, 0}, {"300 draws, 32 patches", 300, 32, 8, 0, 1, 0}, {"300 draws, 1 patch", 300, 1, 8, 0, 1, 0},
  {"300 draws, 32 patches, level 1", 300, 32, 1, 0, 1, 0}, {"300 draws, all hidden", 300, 32, 8, 1.1f, 1, 0}, {"300 draws with plain draws between", 300, 32, 8, 0, 1, 1},
  {"5 draws in each of 60 passes", 5, 32, 8, 0, 60, 0}, {"1 large draw in each of 10 passes", 1, 9600, 8, 0, 10, 0},
  {"1 draw, 4096 patches, level 1", 1, 4096, 1, 0, 1, 0}, {"the same, every 400th at level 64", 1, 4096, 1, -400, 1, 0}};
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (frame %d)\nFAIL\n", #x, r_, frame); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
enum { STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT | VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT };
static int frame = -1;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int frames = c > 2 ? atoi(a[2]) : 60, only = c > 3 ? atoi(a[3]) : -1;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkPhysicalDeviceFeatures ft = {.tessellationShader = 1}; VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .pEnabledFeatures = &ft, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkCreateFence); F(vkWaitForFences); F(vkResetFences);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkImage im[2]; VkImageView iv[2]; VkFormat fm[2] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT};
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  for (int i = 0; i < 2; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = i ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(d, im[i], &mr); VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)}; VkDeviceMemory m; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {i ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  VkBuffer buf; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = W * H * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &buf)); VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, buf, &mr); uint8_t *px;
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 6)}; VkDeviceMemory m; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  const uint32_t *code[5] = {vs, plain, tcs, tes, fs}; size_t size[5] = {sizeof vs, sizeof plain, sizeof tcs, sizeof tes, sizeof fs};
  VkShaderModule sm[5]; for (int i = 0; i < 5; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size[i], .pCode = code[i]}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkPushConstantRange pc = {STAGES, 0, 16}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
#define ST(bit, n) {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = bit, .module = sm[n], .pName = "main"}
  VkPipelineShaderStageCreateInfo ss[2][4] = {{ST(1, 1), ST(16, 4)}, {ST(1, 0), ST(2, 2), ST(4, 3), ST(16, 4)}};
  VkPipelineTessellationStateCreateInfo te = {VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO, .patchControlPoints = 1};
  VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST}; VkViewport vp = {0, 0, W, H, 0, 1}; VkRect2D sc = {{0, 0}, {W, H}};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc}; VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineDepthStencilStateCreateInfo dz = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL}; VkPipelineColorBlendAttachmentState cb = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &cb};
  VkPipelineRenderingCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm[0], .depthAttachmentFormat = fm[1]};
  VkPipeline pipe[2];
  for (int i = 0; i < 2; i++) { ia.topology = i ? VK_PRIMITIVE_TOPOLOGY_PATCH_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &pi, .stageCount = i ? 4 : 2, .pStages = ss[i], .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pTessellationState = i ? &te : 0, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &dz, .pColorBlendState = &bl, .layout = pl}; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[i])); }
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBuffer cmd[SLOTS]; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = SLOTS}; CHECK(vkAllocateCommandBuffers(d, &ca, cmd));
  VkFence fe[SLOTS]; VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT}; for (int i = 0; i < SLOTS; i++) CHECK(vkCreateFence(d, &fi, 0, &fe[i]));
  for (int x = 0; x < (int)(sizeof scene / sizeof *scene); x++) for (int tess = 0; tess < 2; tess++) {
  if (only >= 0 && x != only) continue;
  struct { int cols, rows, level; float hidden; } k = {120, 80, getenv("LEVEL") ? atoi(getenv("LEVEL")) : scene[x].level, scene[x].hidden}; int passes = scene[x].passes, per = k.level * k.level * 6; double t0 = 0;
  if (!tess && (k.hidden > 1 || k.hidden < 0)) continue;
  for (frame = 0; frame < frames + SLOTS; frame++) {
    int s = frame % SLOTS; CHECK(vkWaitForFences(d, 1, &fe[s], 1, 20000000000ull)); CHECK(vkResetFences(d, 1, &fe[s])); if (frame == SLOTS) t0 = now(); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cmd[s], &bi));
    for (int z = 0; z < passes; z++) {
      VkImageMemoryBarrier mb[2] = {{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[0], .subresourceRange = {1, 0, 1, 0, 1}}, {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[1], .subresourceRange = {2, 0, 1, 0, 1}}}; vkCmdPipelineBarrier(cmd[s], 0x10000, 0x10000, 0, 0, 0, 0, 0, 2, mb);
      VkRenderingAttachmentInfo at[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[0], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[1], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .clearValue.depthStencil.depth = 1}};
      VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = sc, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &at[0], .pDepthAttachment = &at[1]}; vkCmdBeginRendering(cmd[s], &ri); vkCmdBindPipeline(cmd[s], VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[tess]); vkCmdPushConstants(cmd[s], pl, STAGES, 0, 16, &k);
      for (int l = 0; l < scene[x].draws; l++) { int first = (z * scene[x].draws + l) * scene[x].patches % 9600, u = tess ? 1 : per; vkCmdDraw(cmd[s], scene[x].patches * u, 1, first * u, 0);
        if (scene[x].mix && tess) { vkCmdBindPipeline(cmd[s], VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[0]); vkCmdDraw(cmd[s], 6, 1, first * per, 0); vkCmdBindPipeline(cmd[s], VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[1]); } } vkCmdEndRendering(cmd[s]);
    }
    VkMemoryBarrier gb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cmd[s], 0x10000, 0x10000, 0, 1, &gb, 0, 0, 0, 0);
    VkBufferImageCopy cr = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cmd[s], im[0], VK_IMAGE_LAYOUT_GENERAL, buf, 1, &cr); vkCmdPipelineBarrier(cmd[s], 0x10000, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &gb, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cmd[s]));
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd[s]}; CHECK(vkQueueSubmit(q, 1, &su, fe[s]));
  }
  for (int i = 0; i < SLOTS; i++) CHECK(vkWaitForFences(d, 1, &fe[i], 1, 20000000000ull));
  double ms_ = (now() - t0) / frames; long lit = 0, red = 0; for (int i = 0; i < W * H; i++) { lit += px[i * 4 + 2] != 0; red += px[i * 4]; }
  printf("%-36s %-11s %8.2f ms  pixels %ld  red %ld\n", scene[x].name, tess ? "tessellated" : "plain", ms_, lit, red);
  }
  puts("OK"); _exit(0);
}
