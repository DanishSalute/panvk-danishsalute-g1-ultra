// Draws many small triangles in many render passes, with a barrier after each pass, so that vertex work can run several passes ahead of pixels.
// Every pixel checks the values of its triangle. Geometry memory that is used again too early shows up as wrong pixels.
// MIX=1 makes the passes as different as in a game: no draws at all, many small draws, several layers, with depth, in several submissions.
// usage: aheadtest <driver .so | libvulkan.so> [rounds] [passes per round] [squares per side] [pixel work]
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 512, MAX = 64 };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/aheadtest_vs.inc"
;
static const uint32_t fs[] =
#include "shaders/aheadtest_fs.inc"
;
static uint32_t seed = 1; static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 20, passes = c > 3 ? atoi(a[3]) : 32, columns = c > 4 ? atoi(a[4]) : 128, work = c > 5 ? atoi(a[5]) : 200; if (passes > MAX) passes = MAX; int mix = getenv("MIX") != 0; seed = getenv("SEED") ? atoi(getenv("SEED")) : 1;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in)); uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout);
  F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants);
  F(vkCmdDraw); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
// The first memory type that has every flag of want. Stops at the end of the list: asking for a combination no type has used
// to run past it and hand the driver a random index (64, 96), and wrong pixels followed in about one run of three.
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); _exit(1); } t_; })
  VkFormat fm = VK_FORMAT_R32_UINT; VkImage im[MAX], zm; VkImageView iv[MAX], zv; enum { LAYERS = 12 };
  for (int i = 0; i < passes; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm, .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = mix ? LAYERS : 1, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    vkGetImageMemoryRequirements(d, im[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY, .format = fm, .subresourceRange = {1, 0, 1, 0, mix ? LAYERS : 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  { VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_D32_SFLOAT, .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = LAYERS, .samples = 1, .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT}; CHECK(vkCreateImage(d, &ci, 0, &zm));
    vkGetImageMemoryRequirements(d, zm, &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, zm, m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = zm, .viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY, .format = VK_FORMAT_D32_SFLOAT, .subresourceRange = {2, 0, 1, 0, LAYERS}}; CHECK(vkCreateImageView(d, &vi, 0, &zv)); }
  VkBuffer b; uint32_t *px; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = SIDE * SIDE * 4ull * passes, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); /* host visible and coherent: no type is coherent and cached at once */ CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  struct { uint32_t columns, seed, work; } push = {columns, 0, work}; VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = MAX + 1}; VkCommandBuffer cbs[MAX + 1]; CHECK(vkAllocateCommandBuffers(d, &ca, cbs));
#define cb cbs[now]
#define MODULE(code) ({ VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof code, .pCode = code}; VkShaderModule s_; CHECK(vkCreateShaderModule(d, &si, 0, &s_)); s_; })
  VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = MODULE(vs), .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = MODULE(fs), .pName = "main"}};
  VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkViewport vp = {0, 0, SIDE, SIDE, 0, 1}; VkRect2D sr = {{0, 0}, {SIDE, SIDE}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at}; VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm, .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT}; VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
  VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .layout = pl}; VkPipeline pipe[2]; gp.pDepthStencilState = &zs; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[1])); ri.depthAttachmentFormat = 0; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[0]));
  long wrong = 0, bad = 0;
  for (int round = 0; round < rounds; round++) {
    int now = 0; int empty[MAX] = {0}; if (getenv("SHOW")) printf("round %d\n", round); CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi)); VkImageMemoryBarrier ib[MAX];
    for (int i = 0; i < passes; i++) ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[i], .subresourceRange = {1, 0, 1, 0, mix ? LAYERS : 1}}; VkImageMemoryBarrier zb = ib[0]; zb.image = zm; zb.subresourceRange = (VkImageSubresourceRange){2, 0, 1, 0, LAYERS}; vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &zb);
    vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, passes, ib); VkMemoryBarrier all = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    for (int i = 0; i < passes; i++) {
      VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[i], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = sr, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra};
      VkRenderingAttachmentInfo za = ra; za.imageView = zv; za.clearValue.depthStencil.depth = 1; int depth = mix && rnd(2), parts = mix ? 1 + rnd(rnd(3) ? 4 : 64) : 1; empty[i] = mix && rnd(4) == 0; if (depth) rn.pDepthAttachment = &za; if (mix && rnd(4) == 0) rn.layerCount = 1 + rnd(LAYERS);
      if (mix && rnd(5) == 0) { CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; if (rnd(2)) CHECK(vkQueueSubmit(q, 1, &su, 0)); else CHECK(vkQueueSubmit(q, 1, &su, 0)); now++; CHECK(vkBeginCommandBuffer(cb, &bi)); }
      vkCmdBeginRendering(cb, &rn); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[depth]); push.seed = round * 100 + i; push.columns = i % 3 ? columns : columns / 4 + 1; if (mix) push.columns = 1 + rnd(rnd(2) ? 8 : columns); if (mix) push.work = rnd(3) ? rnd(50) : rnd(4000); vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); if (!empty[i]) for (uint32_t k = 0, all = push.columns * push.columns; k < parts; k++) { uint32_t from = (uint64_t)all * k / parts, to = (uint64_t)all * (k + 1) / parts; if (to > from) vkCmdDraw(cb, (to - from) * 6, 1, from * 6, 0); } vkCmdEndRendering(cb);
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &all, 0, 0, 0, 0);
    }
    for (int i = 0; i < passes; i++) { VkBufferImageCopy co = {.bufferOffset = SIDE * SIDE * 4ull * i, .imageSubresource = {1, 0, 0, 1}, .imageExtent = {SIDE, SIDE, 1}}; vkCmdCopyImageToBuffer(cb, im[i], VK_IMAGE_LAYOUT_GENERAL, b, 1, &co); }
    VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
    CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
    for (int i = 0; i < passes; i++) { long k = 0, first = -1; for (long w = 0; w < SIDE * SIDE; w++) if (px[i * (long)SIDE * SIDE + w] != (empty[i] ? 0 : 1) && !k++) first = w; if (k) { wrong += k; if (bad++ < 5) printf("round %d pass %d: %ld wrong pixels, first at %ld %ld: %u\n", round, i, k, first % SIDE, first / SIDE, px[i * (long)SIDE * SIDE + first]); } }
  }
  printf("%d rounds of %d passes, %ld passes wrong, %ld pixels\n", rounds, passes, bad, wrong); puts(bad ? "FAIL" : "OK"); _exit(bad != 0);
}
