// Submits one command buffer several times, with a huge scene and with a single triangle in turn. The size comes from an indirect draw.
// usage: resubmittest <driver .so> [rounds] [million triangles]      Run it with PANVK_KBASE_HEAP_CHUNKS=8,8, so that the huge scene runs out of
// geometry memory. The GPU then renders it in parts, and nothing of that may be left in the command buffer. Every picture is compared
// with one from a freshly recorded command buffer. Up to v0.1.0-dev23 the single triangle had the huge scene behind it.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 1280, H = 720, SLOTS = 1 };
static const uint32_t vs[] =
#include "shaders/drawtest_vert.inc"
;
static const uint32_t fs[] =
#include "shaders/drawtest_frag.inc"
;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (frame %d)\nFAIL\n", #x, r_, frame); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static int frame = -1;
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 20; double mtri = c > 3 ? atof(a[3]) : 2;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDrawIndirect); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkCreateFence); F(vkWaitForFences); F(vkResetFences);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkImage im[2]; VkImageView iv[2]; VkFormat fm[2] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT};
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  for (int i = 0; i < 2; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = i ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(d, im[i], &mr); VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)}; VkDeviceMemory m; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {i ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  VkBuffer buf; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = W * H * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &buf)); VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, buf, &mr); uint8_t *px;
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 6)}; VkDeviceMemory m; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  VkShaderModule sm[2]; for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof fs : sizeof vs, .pCode = i ? fs : vs}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT, 0, 16}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = sm[0], .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sm[1], .pName = "main"}};
  VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST}; VkViewport vp = {0, 0, W, H, 0, 1}; VkRect2D sc = {{0, 0}, {W, H}};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc}; VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineDepthStencilStateCreateInfo dz = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS}; VkPipelineColorBlendAttachmentState cb = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &cb};
  VkPipelineRenderingCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm[0], .depthAttachmentFormat = fm[1]};
  VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &pi, .stageCount = 2, .pStages = ss, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &dz, .pColorBlendState = &bl, .layout = pl}; VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe));
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBuffer cmd[SLOTS]; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = SLOTS}; CHECK(vkAllocateCommandBuffers(d, &ca, cmd));
  VkFence fe; VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; CHECK(vkCreateFence(d, &fi, 0, &fe));
  VkBuffer args; bc.size = 256; bc.usage = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT; CHECK(vkCreateBuffer(d, &bc, 0, &args)); vkGetBufferMemoryRequirements(d, args, &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6);
  VkDrawIndirectCommand *ar; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, args, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&ar));
  struct { int cols, rows, layers; float shift; } k = {320, 180, 1, 0.0007f}; k.layers = (int)(mtri * 1e6 / (k.cols * k.rows * 2)); if (k.layers < 1) k.layers = 1;
  // Scenes 0 and 1 from fresh command buffers are the reference. After that the same one is used for both scenes in turn.
  uint64_t want[2] = {0}; int wrong = 0; VkCommandBuffer cb1 = cmd[0];
  for (frame = 0; frame < rounds + 2; frame++) {
    int huge = !(frame & 1), fresh = frame < 3;
    if (fresh) {
      VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb1, &bi));
      VkImageMemoryBarrier mb[2] = {{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[0], .subresourceRange = {1, 0, 1, 0, 1}}, {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[1], .subresourceRange = {2, 0, 1, 0, 1}}}; vkCmdPipelineBarrier(cb1, 0x10000, 0x10000, 0, 0, 0, 0, 0, 2, mb);
      VkRenderingAttachmentInfo at[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[0], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[1], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .clearValue.depthStencil.depth = 1}};
      VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = sc, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &at[0], .pDepthAttachment = &at[1]}; vkCmdBeginRendering(cb1, &ri); vkCmdBindPipeline(cb1, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); vkCmdPushConstants(cb1, pl, VK_SHADER_STAGE_VERTEX_BIT, 0, 16, &k);
      vkCmdDrawIndirect(cb1, args, 0, 1, sizeof *ar); vkCmdEndRendering(cb1);
      VkMemoryBarrier gb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb1, 0x10000, 0x10000, 0, 1, &gb, 0, 0, 0, 0);
      VkBufferImageCopy cr = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cb1, im[0], VK_IMAGE_LAYOUT_GENERAL, buf, 1, &cr); vkCmdPipelineBarrier(cb1, 0x10000, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &gb, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cb1));
    }
    *ar = (VkDrawIndirectCommand){huge ? k.cols * k.rows * 6 : 3, huge ? k.layers : 1, 0, 0};
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb1}; CHECK(vkQueueSubmit(q, 1, &su, fe)); CHECK(vkWaitForFences(d, 1, &fe, 1, 20000000000ull)); CHECK(vkResetFences(d, 1, &fe));
    uint64_t sum = 1469598103934665603ull; long lit = 0; for (int i = 0; i < W * H; i++) { uint32_t v; memcpy(&v, px + i * 4, 4); sum = (sum ^ v) * 1099511628211ull; lit += (v & 0xffffff) != 0; }
    if (frame < 2) { want[!huge] = sum; printf("%s: drawn pixels %ld, picture %016llx\n", huge ? "huge scene" : "one triangle", lit, (unsigned long long)sum); }
    else if (sum != want[!huge] && ++wrong < 4) printf("submission %d, %s: drawn pixels %ld, picture %016llx\n", frame - 1, huge ? "huge scene" : "one triangle", lit, (unsigned long long)sum);
  }
  printf("%d of %d pictures wrong\n%s\n", wrong, rounds, wrong ? "FAIL" : "OK"); _exit(wrong != 0);
}
