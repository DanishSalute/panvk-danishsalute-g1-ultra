// Runs jobs that need little and much scratch memory at the same time and checks that they do not overwrite each other.
// usage: scratchtest <driver .so> [rounds]     ONE=1 puts all jobs in one command buffer instead of alternating between two.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
static const uint32_t small[] =
#include "shaders/scratchtest_small.inc"
;
static const uint32_t big[] =
#include "shaders/scratchtest_big.inc"
;
static int round_ = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (round %d)\nFAIL\n", #x, r_, round_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 40, one = getenv("ONE") != 0;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; } PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkAllocateMemory); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreatePipelineLayout); F(vkCreateComputePipelines); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdBindPipeline); F(vkCmdBindDescriptorSets); F(vkCmdPushConstants); F(vkCmdDispatch); F(vkQueueSubmit); F(vkQueueWaitIdle);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkBuffer buf; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 256, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &buf)); VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, buf, &mr); int t = 0; while (!((mr.memoryTypeBits >> t & 1) && (mp.memoryTypes[t].propertyFlags & 6) == 6)) t++;
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t}; VkDeviceMemory m; volatile uint32_t *px; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px)); px[0] = px[1] = 0;
  VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}; VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb}; VkDescriptorSetLayout dl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &dl));
  VkPushConstantRange pc = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 8}; VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &dl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &pi, 0, &pl)); VkPipeline pipe[2];
  for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof big : sizeof small, .pCode = i ? big : small}; VkShaderModule sm; CHECK(vkCreateShaderModule(d, &si, 0, &sm)); VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm, .pName = "main"}, .layout = pl}; CHECK(vkCreateComputePipelines(d, 0, 1, &ci, 0, &pipe[i])); }
  VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}; VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp)); VkDescriptorSetAllocateInfo sa = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &dl}; VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(d, &sa, &ds));
  VkDescriptorBufferInfo bi = {buf, 0, 256}; VkWriteDescriptorSet wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bi}; vkUpdateDescriptorSets(d, 1, &wr, 0, 0);
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); enum { NC = 8 }; VkCommandBuffer cb[NC]; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = NC}; CHECK(vkAllocateCommandBuffers(d, &ca, cb));
  uint32_t groups = 0; for (round_ = 0; round_ < rounds; round_++) {
    for (int i = 0; i < NC; i++) { VkCommandBufferBeginInfo b2 = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb[i], &b2)); vkCmdBindDescriptorSets(cb[i], VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, 0);
      for (int k = 0; k < 8; k++) { int w = one ? k & 1 : i & 1; uint32_t v[2] = {round_ * 64 + i * 8 + k, w ? 200 : 2000}; vkCmdBindPipeline(cb[i], VK_PIPELINE_BIND_POINT_COMPUTE, pipe[w]); vkCmdPushConstants(cb[i], pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, v); vkCmdDispatch(cb[i], 48, 1, 1); groups += 48; } CHECK(vkEndCommandBuffer(cb[i])); }
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = NC, .pCommandBuffers = cb}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q)); }
  int ok = !px[0] && px[1] == groups; printf("%s: %u of %u jobs had their scratch memory changed, %u of %u groups ran\n%s\n", one ? "one command buffer" : "separate command buffers", px[0], groups * 64, px[1], groups, ok ? "OK" : "FAIL"); _exit(!ok);
}
