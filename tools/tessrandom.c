// Random tessellated draws in one or more render passes, mixed with plain draws, geometry shader draws, barriers, dispatches, indirect draws,
// conditional rendering, secondary command buffers and command buffers that run several times. Prints a checksum for each round.
// usage: tessrandom <driver .so> [rounds] [first seed]      Compare the output with and without PANVK_TESS_BATCH=0: it must be the same.
// BIG=1 makes fewer, much larger draws with levels up to 64, some with more triangles than fit into memory at once. Compare with PANVK_TESS_CHUNK=0.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 640, H = 480, SECS = 4, IDX = 16384 };
#define S(n) static const uint32_t n[] =
S(vs)
#include "shaders/tessrandom_vs.inc"
;
S(pvs)
#include "shaders/tessrandom_pvs.inc"
;
S(tcs_tri)
#include "shaders/tessrandom_tcs_tri.inc"
;
S(tcs_quad)
#include "shaders/tessrandom_tcs_quad.inc"
;
S(tes_tri)
#include "shaders/tessrandom_tes_tri.inc"
;
S(tes_quad)
#include "shaders/tessrandom_tes_quad.inc"
;
S(tes_line)
#include "shaders/tessrandom_tes_line.inc"
;
S(gs)
#include "shaders/tessrandom_gs.inc"
;
S(fs)
#include "shaders/tessrandom_fs.inc"
;
S(cs)
#include "shaders/tessrandom_cs.inc"
;
static int round_ = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (round %d)\nFAIL\n", #x, r_, round_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static uint64_t rs; static uint32_t rnd(uint32_t n) { rs = rs * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(rs >> 33) % n; }
static float rf(void) { return rnd(4096) / 4096.0f; }
struct push { float rect[4], col[4]; int level, mode; };
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int burst = getenv("BURST") ? atoi(getenv("BURST")) : 20, rounds = c > 2 ? atoi(a[2]) : 50, seed = c > 3 ? atoi(a[3]) : 0;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; } PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceConditionalRenderingFeaturesEXT fc = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT, .conditionalRendering = 1}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &fc, .dynamicRendering = 1};
  VkPhysicalDeviceFeatures ft = {.tessellationShader = 1, .geometryShader = 1, .vertexPipelineStoresAndAtomics = 1, .drawIndirectFirstInstance = 1}; const char *ext[] = {"VK_EXT_conditional_rendering"};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 1, .ppEnabledExtensionNames = ext, .pEnabledFeatures = &ft}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets);
  F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateComputePipelines); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkResetCommandPool); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdDrawIndexed); F(vkCmdDrawIndirect);
  F(vkCmdBindVertexBuffers); F(vkCmdBindIndexBuffer); F(vkCmdBindDescriptorSets); F(vkCmdDispatch); F(vkCmdExecuteCommands); F(vkCmdCopyImageToBuffer); F(vkCmdFillBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCmdBeginConditionalRenderingEXT); F(vkCmdEndConditionalRenderingEXT);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m;
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; t_; })
  VkFormat fm[2] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT}; VkImage im[2]; VkImageView iv[2];
  for (int i = 0; i < 2; i++) { VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = i ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    vkGetImageMemoryRequirements(d, im[i], &mr); VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)}; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {i ? 2 : 1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i])); }
  // 0: picture, 1: corner data, 2: vertex numbers, 3: indices, 4: indirect draws, 5: conditions
  VkBuffer b[6]; void *px[6]; VkDeviceSize size[6] = {W * H * 4, 1024 * 16, IDX * 4 + 4096, IDX * 4 + 4096, 65536, 4096};
  for (int i = 0; i < 6; i++) { VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size[i], .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_CONDITIONAL_RENDERING_BIT_EXT}; CHECK(vkCreateBuffer(d, &bc, 0, &b[i]));
    vkGetBufferMemoryRequirements(d, b[i], &mr); VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 6)}; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b[i], m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, &px[i])); }
  VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL}; VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}; VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps}; VkDescriptorPool dpool; CHECK(vkCreateDescriptorPool(d, &dp, 0, &dpool)); VkDescriptorSet set; VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dpool, .descriptorSetCount = 1, .pSetLayouts = &sl}; CHECK(vkAllocateDescriptorSets(d, &da, &set));
  VkDescriptorBufferInfo bi = {b[1], 0, VK_WHOLE_SIZE}; VkWriteDescriptorSet wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bi}; vkUpdateDescriptorSets(d, 1, &wr, 0, 0);
  VkPushConstantRange pc = {VK_SHADER_STAGE_ALL, 0, sizeof(struct push)}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
#define MOD(n) ({ VkShaderModule m_; VkShaderModuleCreateInfo i_ = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof n, .pCode = n}; CHECK(vkCreateShaderModule(d, &i_, 0, &m_)); m_; })
#define ST(bit, n) {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = bit, .module = MOD(n), .pName = "main"}
  VkPipelineShaderStageCreateInfo ss[5][4] = {{ST(1, vs), ST(2, tcs_tri), ST(4, tes_tri), ST(16, fs)}, {ST(1, vs), ST(2, tcs_quad), ST(4, tes_quad), ST(16, fs)}, {ST(1, vs), ST(2, tcs_quad), ST(4, tes_line), ST(16, fs)}, {ST(1, pvs), ST(16, fs)}, {ST(1, vs), ST(8, gs), ST(16, fs)}};
  int stages[5] = {4, 4, 4, 2, 3}; VkPipeline pipe[8];  // 0 to 2: 3 or 4 control points, 3: plain, 4: geometry shader, 5 to 7: 0 to 2 with 1 control point
  for (int i = 0; i < 8; i++) { int s = i > 4 ? i - 5 : i; VkVertexInputBindingDescription vb = {0, 4, VK_VERTEX_INPUT_RATE_VERTEX}; VkVertexInputAttributeDescription va = {0, 0, VK_FORMAT_R32_UINT, 0}; VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1, .pVertexBindingDescriptions = &vb, .vertexAttributeDescriptionCount = 1, .pVertexAttributeDescriptions = &va};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = s < 3 ? VK_PRIMITIVE_TOPOLOGY_PATCH_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST}; VkPipelineTessellationStateCreateInfo te = {VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO, .patchControlPoints = i > 4 ? 1 : i ? 4 : 3};
    VkViewport vp = {0, 0, W, H, 0, 1}; VkRect2D sc = {{0, 0}, {W, H}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc}; VkPipelineRasterizationStateCreateInfo rsi = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo dz = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = i & 1, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
    // The result depends on the order of the draws
    VkPipelineColorBlendAttachmentState cb = {.colorWriteMask = 15, .blendEnable = 1, .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &cb};
    VkPipelineRenderingCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm[0], .depthAttachmentFormat = fm[1]};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &pi, .stageCount = stages[s], .pStages = ss[s], .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pTessellationState = s < 3 ? &te : 0, .pViewportState = &vt, .pRasterizationState = &rsi, .pMultisampleState = &ms, .pDepthStencilState = &dz, .pColorBlendState = &bl, .layout = pl}; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[i])); }
  VkComputePipelineCreateInfo cpi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = ST(32, cs), .layout = pl}; VkPipeline comp; CHECK(vkCreateComputePipelines(d, 0, 1, &cpi, 0, &comp));
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBuffer cmd[2], sec[SECS * 8]; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 2}; CHECK(vkAllocateCommandBuffers(d, &ca, cmd)); ca.level = 1; ca.commandBufferCount = SECS * 8; CHECK(vkAllocateCommandBuffers(d, &ca, sec));
  for (round_ = seed; round_ < seed + rounds; round_++) {
    rs = round_ * 7919ull + 12345; for (int i = 0; i < 4; i++) rnd(2);
    float *cd = px[1]; for (int i = 0; i < 1024; i++) { cd[i * 4] = rf(); cd[i * 4 + 1] = rf(); cd[i * 4 + 2] = rf(); cd[i * 4 + 3] = rf(); } uint32_t *vn = px[2], *ix = px[3], *ind = px[4], *cond = px[5]; for (int i = 0; i < IDX; i++) { vn[i] = rnd(5000); ix[i] = rnd(IDX); } for (int i = 0; i < 1024; i++) cond[i] = rnd(2); int ni = 0, ns = 0;
    CHECK(vkResetCommandPool(d, cp, 0)); int big = getenv("BIG") != 0, cbs = 1 + rnd(2), times = rnd(10) || big ? 1 + rnd(3) : 300, many = rnd(4) == 0 && !big, odd = rnd(3);
    for (int cc = 0; cc < cbs; cc++) {
      VkCommandBufferBeginInfo be = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT}; CHECK(vkBeginCommandBuffer(cmd[cc], &be)); VkMemoryBarrier gb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
      VkImageMemoryBarrier mb[2] = {{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[0], .subresourceRange = {1, 0, 1, 0, 1}}}; mb[1] = mb[0]; mb[1].image = im[1]; mb[1].subresourceRange.aspectMask = 2;
      if (cc) mb[0].oldLayout = mb[1].oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cmd[cc], 0x10000, 0x10000, 0, 1, &gb, 0, 0, 2, mb); int passes = 1 + rnd(5);
      for (int y = 0; y < passes; y++) {
        int use_sec = odd == 2 && ns < SECS * 8 - 1 && rnd(3) == 0; int load = cc || y ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
        VkRenderingAttachmentInfo at[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[0], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = load}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[1], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = load, .clearValue.depthStencil.depth = 1}};
        VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .flags = use_sec ? VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT : 0, .renderArea = {{0, 0}, {W, H}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &at[0], .pDepthAttachment = &at[1]}; vkCmdBeginRendering(cmd[cc], &ri);
        VkCommandBuffer x = cmd[cc]; if (use_sec) { x = sec[ns++]; VkCommandBufferInheritanceRenderingInfo ir = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm[0], .depthAttachmentFormat = fm[1], .rasterizationSamples = 1}; VkCommandBufferInheritanceInfo ih = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, &ir}; VkCommandBufferBeginInfo bs = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = 6, .pInheritanceInfo = &ih}; CHECK(vkBeginCommandBuffer(x, &bs)); }
        vkCmdBindDescriptorSets(x, 0, pl, 0, 1, &set, 0, 0); vkCmdBindDescriptorSets(x, 1, pl, 0, 1, &set, 0, 0); VkDeviceSize zero = 0; vkCmdBindIndexBuffer(x, b[3], 0, VK_INDEX_TYPE_UINT32); int draws = big ? 1 + rnd(3) : many ? 60 + rnd(60) : 1 + rnd(20), in_cond = 0;
        for (int z = 0; z < draws; z++) {
          int k = rnd(16), w = k < 12 ? (int[]){0, 1, 2, 5, 6, 7}[rnd(6)] : k < 14 ? 3 : odd ? 4 : 1; vkCmdBindPipeline(x, 0, pipe[w]); VkDeviceSize off = rnd(64) * 4; vkCmdBindVertexBuffers(x, 0, 1, &b[2], &off); (void)zero;
          struct push u = {{rf() * 1.6f - 1, rf() * 1.6f - 1, rf() * 0.5f, rf() * 0.5f}, {rf(), rf(), rf(), 1}, 1 + rnd(big ? (rnd(6) ? 7 : 64) : rnd(8) ? 7 : 24), rnd(4)}; vkCmdPushConstants(x, pl, VK_SHADER_STAGE_ALL, 0, sizeof u, &u);
          if (odd == 1 && !in_cond && rnd(12) == 0) { VkConditionalRenderingBeginInfoEXT cr = {VK_STRUCTURE_TYPE_CONDITIONAL_RENDERING_BEGIN_INFO_EXT, .buffer = b[5], .offset = rnd(1024) * 4}; vkCmdBeginConditionalRenderingEXT(x, &cr); in_cond = 1; } else if (in_cond && rnd(4) == 0) { vkCmdEndConditionalRenderingEXT(x); in_cond = 0; }
          int cps = w > 4 ? 1 : w == 0 || w == 3 || w == 4 ? 3 : 4, patches = rnd(20) ? 1 + rnd(40) : 1 + rnd(300), cnt = patches * cps + rnd(cps), inst = rnd(4) ? 1 : 1 + rnd(4), fi = rnd(3) ? 0 : rnd(5), how = rnd(8); if (big) { patches = 300 + rnd(3200); cnt = patches * cps + rnd(cps); }
          if (how < 4) vkCmdDraw(x, cnt, inst, rnd(200), fi); else if (how < 7) vkCmdDrawIndexed(x, cnt, inst, rnd(500), rnd(3) ? 0 : rnd(50), fi);
          else { uint32_t *e = ind + ni * 4; e[0] = cnt; e[1] = inst; e[2] = rnd(100); e[3] = fi; if (vkCmdDrawIndirect) vkCmdDrawIndirect(x, b[4], ni * 16, 1, 16); ni = (ni + 1) % 4000; }
        }
        if (in_cond) vkCmdEndConditionalRenderingEXT(x); if (use_sec) { CHECK(vkEndCommandBuffer(x)); vkCmdExecuteCommands(cmd[cc], 1, &x); } vkCmdEndRendering(cmd[cc]); int k = rnd(4);
        if (k < 3) vkCmdPipelineBarrier(cmd[cc], 0x10000, 0x10000, 0, 1, &gb, 0, 0, 0, 0); else vkCmdPipelineBarrier(cmd[cc], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 1, &gb, 0, 0, 0, 0);
        if (k == 0) { vkCmdBindPipeline(cmd[cc], 1, comp); vkCmdBindDescriptorSets(cmd[cc], 1, pl, 0, 1, &set, 0, 0); vkCmdDispatch(cmd[cc], 16, 1, 1); vkCmdPipelineBarrier(cmd[cc], 0x10000, 0x10000, 0, 1, &gb, 0, 0, 0, 0); }
      }
      vkCmdPipelineBarrier(cmd[cc], 0x10000, 0x10000, 0, 1, &gb, 0, 0, 0, 0);
      if (cc == cbs - 1) { VkBufferImageCopy cr = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cmd[cc], im[0], VK_IMAGE_LAYOUT_GENERAL, b[0], 1, &cr); vkCmdPipelineBarrier(cmd[cc], 0x10000, 0x10000 | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &gb, 0, 0, 0, 0); } CHECK(vkEndCommandBuffer(cmd[cc]));
    }
    for (int t = 0; t < times; t++) { VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = cbs, .pCommandBuffers = cmd}; CHECK(vkQueueSubmit(q, 1, &su, 0)); if (t % burst == burst - 1) CHECK(vkQueueWaitIdle(q)); } CHECK(vkQueueWaitIdle(q));
    uint64_t sum = 1469598103934665603ull; long lit = 0; uint32_t *v = px[0]; for (int i = 0; i < W * H; i++) { sum = (sum ^ v[i]) * 1099511628211ull; lit += (v[i] & 0xffffff) != 0; } printf("round %d pixels %ld picture %016llx\n", round_, lit, (unsigned long long)sum);
  }
  puts("OK"); _exit(0);
}
