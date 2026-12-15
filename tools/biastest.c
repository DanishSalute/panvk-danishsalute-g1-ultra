// Draws one triangle over the whole picture with different depth bias settings and compares the depth in the middle with the formula in the Vulkan spec.
// usage: biastest <driver .so | libvulkan.so>
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 64, FORMATS = 4 };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/depthtest_vs.inc"
;

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  PFN_vkGetPhysicalDeviceFormatProperties fp = (void *)gi(in, "vkGetPhysicalDeviceFormatProperties");
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1}; VkPhysicalDeviceFeatures fe = {.depthBiasClamp = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &fe}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements);
  F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers);
  F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw);
  F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCmdSetDepthBias);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkBuffer b; void *px; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = SIDE * SIDE * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, &px));
  struct { float corner[3][4], colour[4]; uint32_t id, work; } push = {0};
  VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc};
  VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));
  VkShaderModule vm; VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof vs, .pCode = vs}; CHECK(vkCreateShaderModule(d, &si, 0, &vm));

  static const VkFormat formats[FORMATS] = {VK_FORMAT_D16_UNORM, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT}; static const char *names[FORMATS] = {"D16", "X8_D24", "D32", "D24_S8"};
  static const struct { float z, dz, units, clamp, slope; } cases[] = { // depth at the left edge, how much it grows to the right edge, bias settings
    {0.3f, 0, 0, 0, 0}, {0.3f, 0, 100, 0, 0}, {0.3f, 0, 1000, 0, 0}, {0.3f, 0, -1000, 0, 0}, {0.7f, 0, 1000, 0, 0}, {0.05f, 0, 4000, 0, 0},
    {0.2f, 0.5f, 0, 0, 0}, {0.2f, 0.5f, 0, 0, 1}, {0.2f, 0.5f, 0, 0, 4}, {0.2f, 0.5f, 0, 0, -2}, {0.2f, 0.5f, 100, 0, 2}, {0.2f, 0.5f, 100, 0.005f, 4}, {0.6f, -0.5f, 0, 0, 2}};
  int wrong = 0;
  for (int f = 0; f < FORMATS; f++) {
    VkFormatProperties pp; fp(p, formats[f], &pp); if (!(pp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) { printf("%-7s not supported\n", names[f]); continue; }
    int aspect = f == 3 ? 6 : 2; VkImage im; VkImageView iv;
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = formats[f], .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT};
    CHECK(vkCreateImage(d, &ci, 0, &im)); vkGetImageMemoryRequirements(d, im, &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im, m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = formats[f], .subresourceRange = {aspect, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv));
    VkPipelineShaderStageCreateInfo ss = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vm, .pName = "main"};
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp = {0, 0, SIDE, SIDE, 0, 1}; VkRect2D sr = {{0, 0}, {SIDE, SIDE}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .depthBiasEnable = 1, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_ALWAYS};
    VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; VkDynamicState dy = VK_DYNAMIC_STATE_DEPTH_BIAS; VkPipelineDynamicStateCreateInfo dn = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 1, .pDynamicStates = &dy};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .depthAttachmentFormat = formats[f], .stencilAttachmentFormat = f == 3 ? formats[f] : 0};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 1, .pStages = &ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .pDynamicState = &dn, .layout = pl};
    VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe));
    for (int k = 0; k < sizeof cases / sizeof *cases; k++) {
      float z = cases[k].z, dz = cases[k].dz; static const float big[3][2] = {{-1, -1}, {3, -1}, {-1, 3}}; float top = 0;
      for (int v = 0; v < 3; v++) { push.corner[v][0] = big[v][0]; push.corner[v][1] = big[v][1]; push.corner[v][2] = z + dz * (big[v][0] + 1) / 2; push.corner[v][3] = 1; if (push.corner[v][2] > top) top = push.corner[v][2]; }
      CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
      VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im, .subresourceRange = {aspect, 0, 1, 0, 1}}; vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; ra.clearValue.depthStencil.depth = 1;
      VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = sr, .layerCount = 1, .pDepthAttachment = &ra, .pStencilAttachment = f == 3 ? &ra : 0}; vkCmdBeginRendering(cb, &rn); vkCmdBindPipeline(cb, 0, pipe);
      vkCmdSetDepthBias(cb, cases[k].units, cases[k].clamp, cases[k].slope); vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0); vkCmdEndRendering(cb);
      ib.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; ib.oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkBufferImageCopy co = {.imageSubresource = {2, 0, 0, 1}, .imageExtent = {SIDE, SIDE, 1}}; vkCmdCopyImageToBuffer(cb, im, VK_IMAGE_LAYOUT_GENERAL, b, 1, &co);
      VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
      CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
      int at = SIDE / 2 * SIDE + SIDE / 2; double got = f == 0 ? ((uint16_t *)px)[at] / 65535.0 : f == 2 ? ((float *)px)[at] : (((uint32_t *)px)[at] & 0xffffff) / 16777215.0;
      double plain = z + dz * (SIDE / 2 + 0.5) / SIDE, step = f == 0 ? 1 / 65536.0 : f == 2 ? pow(2, floor(log2(top)) - 23) : 1 / 16777216.0, bias = fabs(dz) / SIDE * cases[k].slope + step * cases[k].units;
      if (cases[k].clamp > 0 && bias > cases[k].clamp) bias = cases[k].clamp; double have = got - plain, room = fmax(fabs(bias) * 0.1, 2.5 * (f == 0 ? 1 / 65536.0 : 1e-7));
      int bad = fabs(have - bias) > room; wrong += bad; printf("%-7s z %.2f grows %+.2f units %5g slope %2g clamp %g: bias %+.3e, should be %+.3e, %s", names[f], z, dz, cases[k].units, cases[k].slope, cases[k].clamp, have, bias, bad ? "WRONG" : "ok"); if (bias) printf(" (%.2f times)", have / bias); puts("");
    }
  }
  puts(wrong ? "FAIL" : "OK"); _exit(wrong != 0);
}
