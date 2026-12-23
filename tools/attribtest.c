// Draws with up to 32 vertex inputs from up to 32 vertex buffers. The vertex shader compares every input with the value it must have and
// writes the wrong ones as bits into the picture, so the picture must be exact.
// usage: attribtest <driver .so | libvulkan.so> [inputs, 1,4,16,17,18,20,31,32] [scenes, plain,instanced,indirect,geometry,unread]
// scene plain:     all inputs change per vertex.
// scene instanced: every second input changes per instance, first instance 5.
// scene indirect:  the same, but the GPU reads the draw from a buffer, so it has to add the first instance itself.
// scene geometry:  like instanced with a geometry shader, then the vertex shader runs as a compute job.
// scene unread:    like indirect, 32 inputs and buffers are set but the shader reads only some of them.
// The index buffer is bound before the vertex buffers: a driver that writes past its list of 16 buffers destroys it. As some programs do,
// it does not stop at the limit the driver reports. All buffers hold small numbers and are bound before the render pass, so that such a
// driver draws a wrong picture and not worse.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 64, H = 64, FIRST = 5, FRAMES = 3, SEED = 0x155, AT = 1024, INDEX = 40000, DRAW = 41000, UNI = 41984, SIZE = 65536 };
static const char *now = "start";
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (%s)\nFAIL\n", #x, r_, now); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t v1[] =
#include "shaders/attribtest_vs1.inc"
, v4[] =
#include "shaders/attribtest_vs4.inc"
, v16[] =
#include "shaders/attribtest_vs16.inc"
, v17[] =
#include "shaders/attribtest_vs17.inc"
, v18[] =
#include "shaders/attribtest_vs18.inc"
, v20[] =
#include "shaders/attribtest_vs20.inc"
, v31[] =
#include "shaders/attribtest_vs31.inc"
, v32[] =
#include "shaders/attribtest_vs32.inc"
, gs[] =
#include "shaders/attribtest_gs.inc"
, fs[] =
#include "shaders/attribtest_fs.inc"
;
static const struct { int n; const uint32_t *code; size_t size; } vs[] = {{1, v1, sizeof v1}, {4, v4, sizeof v4}, {16, v16, sizeof v16}, {17, v17, sizeof v17}, {18, v18, sizeof v18}, {20, v20, sizeof v20}, {31, v31, sizeof v31}, {32, v32, sizeof v32}};
static const char *names[] = {"plain", "instanced", "indirect", "geometry", "unread"};
static uint32_t stride(int i) { return 8 + 4 * (i % 3); }

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); if (c < 2) { puts("usage: see the top of the source"); return 1; }
  const char *counts = c > 2 ? a[2] : "1,4,16,17,18,20,31,32", *scenes = c > 3 ? a[3] : "plain,instanced,indirect,geometry,unread";
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  VkPhysicalDeviceProperties pp; ((PFN_vkGetPhysicalDeviceProperties)gi(in, "vkGetPhysicalDeviceProperties"))(p, &pp);
  printf("%s offers %u inputs and %u buffers\n", pp.deviceName, pp.limits.maxVertexInputAttributes, pp.limits.maxVertexInputBindings);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1}; VkPhysicalDeviceFeatures f = {.geometryShader = 1, .drawIndirectFirstInstance = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &f}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory);
  F(vkCreateShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkDestroyPipeline);
  F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants);
  F(vkCmdBindDescriptorSets); F(vkCmdBindIndexBuffer); F(vkCmdBindVertexBuffers); F(vkCmdDrawIndexed); F(vkCmdDrawIndexedIndirect); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkCreateFence); F(vkWaitForFences); F(vkResetFences);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkFormat fm = VK_FORMAT_R32G32_UINT; VkImage im; VkImageView iv; VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
  CHECK(vkCreateImage(d, &ci, 0, &im)); vkGetImageMemoryRequirements(d, im, &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im, m, 0));
  VkImageViewCreateInfo vc = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm, .subresourceRange = {1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vc, 0, &iv));
  VkBuffer b[2]; uint8_t *mem[2]; // 0: everything the draw reads. 1: the picture
  for (int i = 0; i < 2; i++) {
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = i ? W * H * 8 : SIZE, .usage = i ? VK_BUFFER_USAGE_TRANSFER_DST_BIT : VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
    CHECK(vkCreateBuffer(d, &bc, 0, &b[i])); vkGetBufferMemoryRequirements(d, b[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b[i], m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&mem[i]));
  }
  // Buffer i starts at i * AT + 4: the low byte 4 also reads as "32 bit indices" for a driver that writes it over its index buffer state.
  memset(mem[0], 0, SIZE); VkDeviceSize off[32]; VkBuffer same[32];
  for (uint32_t i = 0; i < 32; i++) { off[i] = i * AT + 4; same[i] = b[0]; for (uint32_t e = 0; e < 16; e++) { uint32_t v[2] = {1 + i * 64 + e, (1 + i * 64 + e) ^ SEED}; memcpy(mem[0] + off[i] + e * stride(i), v, 8); } }
  uint32_t index[6] = {FIRST, FIRST + 1, FIRST + 2, FIRST + 2, FIRST + 1, FIRST + 3}; memcpy(mem[0] + INDEX, index, sizeof index);
  VkDrawIndexedIndirectCommand dr = {6, 4, 0, 0, FIRST}; memcpy(mem[0] + DRAW, &dr, sizeof dr); uint32_t seed = SEED; memcpy(mem[0] + UNI, &seed, 4);
  VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT}; VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb}; VkDescriptorSetLayout dl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &dl));
  VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}; VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp));
  VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &dl}; VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(d, &da, &ds));
  VkDescriptorBufferInfo db = {b[0], 0, 16}; VkWriteDescriptorSet dw = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .descriptorCount = 1, .descriptorType = ps.type, .pBufferInfo = &db}; vkUpdateDescriptorSets(d, 1, &dw, 0, 0);
  VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT, 0, 8}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &dl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));
  VkFence fe; VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; CHECK(vkCreateFence(d, &fi, 0, &fe));

  int cases = 0, failed = 0;
  for (const char *s = counts; s; s = strchr(s, ',') ? strchr(s, ',') + 1 : 0) for (int k = 0; k < 5; k++) {
    size_t len = strlen(names[k]); const char *at = strstr(scenes, names[k]); if (!at || (at[len] && at[len] != ',')) continue;
    int want = atoi(s), x = 0; while (x < 8 && vs[x].n != want) x++; if (x == 8) { printf("no shader with %d inputs\nFAIL\n", want); return 1; }
    char text[64]; snprintf(text, sizeof text, "%d inputs, %s", want, names[k]); now = text;
    int geometry = k == 3, indirect = k == 2 || k == 4, set = k == 4 ? 32 : want; uint32_t push[2] = {k ? 0xaaaaaaaa : 0, FIRST};
    const uint32_t *code[3] = {vs[x].code, fs, gs}; size_t size[3] = {vs[x].size, sizeof fs, sizeof gs}; VkShaderStageFlagBits st[3] = {VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_STAGE_GEOMETRY_BIT};
    VkPipelineShaderStageCreateInfo ss[3]; for (int i = 0; i < 2 + geometry; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size[i], .pCode = code[i]}; ss[i] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = st[i], .pName = "main"}; CHECK(vkCreateShaderModule(d, &si, 0, &ss[i].module)); }
    VkVertexInputBindingDescription vb[32]; VkVertexInputAttributeDescription va[32];
    for (uint32_t i = 0; i < 32; i++) { vb[i] = (VkVertexInputBindingDescription){i, stride(i), push[0] >> i & 1}; va[i] = (VkVertexInputAttributeDescription){i, i, VK_FORMAT_R32G32_UINT, 0}; }
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = set, .pVertexBindingDescriptions = vb, .vertexAttributeDescriptionCount = set, .pVertexAttributeDescriptions = va};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp = {0, 0, W, H, 0, 1}; VkRect2D sr = {{0, 0}, {W, H}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba}; VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2 + geometry, .pStages = ss, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .layout = pl};
    VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe)); int bad = 0; uint32_t bits = 0;
    for (int frame = 0; frame < FRAMES; frame++) {
      memset(mem[1], 0, W * H * 8); CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
      vkCmdBindIndexBuffer(cb, b[0], INDEX, VK_INDEX_TYPE_UINT32); vkCmdBindVertexBuffers(cb, 0, set, same, off);
      VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im, .subresourceRange = {1, 0, 1, 0, 1}}; vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = sr, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra}; vkCmdBeginRendering(cb, &rn);
      uint32_t dyn = UNI; vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &ds, 1, &dyn); vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_VERTEX_BIT, 0, 8, push);
      if (indirect) vkCmdDrawIndexedIndirect(cb, b[0], DRAW, 1, 0); else vkCmdDrawIndexed(cb, 6, 4, 0, 0, FIRST);
      vkCmdEndRendering(cb); ib.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; ib.oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cb, im, VK_IMAGE_LAYOUT_GENERAL, b[1], 1, &co);
      VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
      CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &su, fe)); CHECK(vkWaitForFences(d, 1, &fe, 1, 5000000000ull)); CHECK(vkResetFences(d, 1, &fe));
      const uint32_t *px = (const void *)mem[1]; int off_ = 0; for (int y = 0; y < H; y++) for (int z = 0; z < W; z++, px += 2) { off_ += px[0] != 0 || px[1] != 0x5000 + FIRST + (y / (H / 2)) * 2 + z / (W / 2); bits |= px[0]; } if (off_ > bad) bad = off_;
    }
    cases++; failed += bad > 0; if (bad) printf("%s: WRONG, %d of %d pixels, wrong inputs %08x\n", text, bad, W * H, bits); else printf("%s: exact\n", text);
    vkDestroyPipeline(d, pipe, 0);
  }
  printf("%d of %d cases wrong\n%s\n", failed, cases, failed || !cases ? "FAIL" : "OK"); _exit(failed || !cases);
}
