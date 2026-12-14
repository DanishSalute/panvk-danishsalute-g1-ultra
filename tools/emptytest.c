// Render passes without any attachment, as large as the driver allows and with all layers, as DXVK uses them when a shader only writes memory.
// Draws with random viewports and scissors count their pixels in a buffer. Compares the counts with the processor, and prints the time of the slowest pass.
// usage: emptytest <driver .so | libvulkan.so> [rounds] [largest size, 0 = what the driver allows]
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 512 };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/emptytest_vs.inc"
;
static const uint32_t vs_layer[] =
#include "shaders/emptytest_vs_layer.inc"
;
static const uint32_t fs[] =
#include "shaders/emptytest_fs.inc"
;
static uint32_t seed = 1; static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 100; uint32_t most = c > 3 ? atoi(a[3]) : 0; void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in)); uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp); VkPhysicalDeviceProperties pp; ((PFN_vkGetPhysicalDeviceProperties)gi(in, "vkGetPhysicalDeviceProperties"))(p, &pp);
  uint32_t W = pp.limits.maxFramebufferWidth, H = pp.limits.maxFramebufferHeight, layers = pp.limits.maxFramebufferLayers; if (most) W = H = most;
  VkPhysicalDeviceVulkan12Features h12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}; VkPhysicalDeviceFeatures2 h2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &h12}; ((PFN_vkGetPhysicalDeviceFeatures2)gi(in, "vkGetPhysicalDeviceFeatures2"))(p, &h2); int layered = h12.shaderOutputLayer;
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .shaderOutputLayer = layered};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &f12, .dynamicRendering = 1}; VkPhysicalDeviceFeatures fe = {.fragmentStoresAndAtomics = 1, .geometryShader = h2.features.geometryShader};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &fe}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkAllocateMemory); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers);
  F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdSetViewport); F(vkCmdSetScissor); F(vkCmdBindDescriptorSets); F(vkQueueSubmit); F(vkQueueWaitIdle);
  F(vkCreateDescriptorSetLayout); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; uint32_t *count; VkBuffer b; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = SIDE * SIDE * 4, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
  CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr); ma.allocationSize = mr.size; while (!(mr.memoryTypeBits >> ma.memoryTypeIndex & 1) || (mp.memoryTypes[ma.memoryTypeIndex].propertyFlags & 6) != 6) ma.memoryTypeIndex++;
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&count));
  VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT}; VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}; VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp));
  VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(d, &da, &ds)); VkDescriptorBufferInfo bi = {b, 0, VK_WHOLE_SIZE};
  VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bi}; vkUpdateDescriptorSets(d, 1, &w, 0, 0);
  struct { uint32_t side, layer; } push = {SIDE, 0}; VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc};
  VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl)); VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb)); VkPipeline pipe[2] = {0};
#define MODULE(code) ({ VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof code, .pCode = code}; VkShaderModule s_; CHECK(vkCreateShaderModule(d, &si, 0, &s_)); s_; })
  for (int k = 0; k < 1 + layered; k++) {
    VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = k ? MODULE(vs_layer) : MODULE(vs), .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = MODULE(fs), .pName = "main"}};
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1}; VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1}; VkDynamicState dy[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo dn = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dy};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .pDynamicState = &dn, .layout = pl}; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[k]));
  }
  static uint32_t want[SIDE * SIDE]; int wrong = 0; double worst[2] = {0};
  for (int round = 0; round < rounds; round++) {
    memset(count, 0, SIDE * SIDE * 4); memset(want, 0, sizeof want); int uses_layers = layered && rnd(8) == 0; uint32_t lay = uses_layers ? 1 + rnd(8) : layers;
    CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo be = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &be)); VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {uses_layers ? SIDE : W, uses_layers ? SIDE : H}}, .layerCount = lay}; vkCmdBeginRendering(cb, &rn);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &ds, 0, 0);
    for (int i = rnd(5); i > 0; i--) {
      int k = uses_layers && rnd(2); VkViewport v = {rnd(300), rnd(300), 1 + rnd(400), 1 + rnd(400), 0, 1}; if (rnd(4) == 0) { v.y += v.height; v.height = -v.height; } VkRect2D s = {{rnd(300), rnd(300)}, {rnd(400), rnd(400)}}; if (rnd(6) == 0) s = (VkRect2D){{0, 0}, {W, H}}; if (uses_layers) { if (s.offset.x + s.extent.width > SIDE) s.extent.width = SIDE - s.offset.x; if (s.offset.y + s.extent.height > SIDE) s.extent.height = SIDE - s.offset.y; }
      push.layer = k ? rnd(lay) : 0; vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[k]); vkCmdSetViewport(cb, 0, 1, &v); vkCmdSetScissor(cb, 0, 1, &s); vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0);
      uint32_t top = v.height < 0 ? v.y + v.height : v.y, high = v.height < 0 ? -v.height : v.height; for (uint32_t y = 0; y < SIDE; y++) for (uint32_t x = 0; x < SIDE; x++) if (x >= v.x && x < v.x + v.width && y >= top && y < top + high && x >= s.offset.x && x - s.offset.x < s.extent.width && y >= s.offset.y && y - s.offset.y < s.extent.height) want[y * SIDE + x] += 1 + push.layer * 1000;
    }
    vkCmdEndRendering(cb); VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cb));
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; double t = now(); CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q)); t = now() - t; if (t > worst[uses_layers]) worst[uses_layers] = t;
    int bad = 0, at = 0; for (int i = 0; i < SIDE * SIDE; i++) if (count[i] != want[i] && !bad++) at = i; if (bad && wrong++ < 5) printf("round %d: %d wrong pixels, first at %d %d: %u, expected %u\n", round, bad, at % SIDE, at / SIDE, count[at], want[at]);
  }
  printf("%d rounds, %d wrong, %u x %u with %u layers: slowest pass %.1f ms, with chosen layers %.1f ms\n", rounds, wrong, W, H, layers, worst[0], worst[1]); puts(wrong ? "FAIL" : "OK"); _exit(wrong != 0);
}
