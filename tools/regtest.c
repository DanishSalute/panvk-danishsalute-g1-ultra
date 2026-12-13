// Runs the shaders from regtest.py and prints a checksum of what each one calculated.
// usage: regtest <driver .so | libvulkan.so> <file.spv> ...      The output must be the same on every driver.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { THREADS = 4096 };
static const char *current = "start";
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (%s)\nFAIL\n", #x, r_, current); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  void *h = dlopen(a[1], RTLD_NOW);
  if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
  VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkAllocateMemory); F(vkBindBufferMemory); F(vkMapMemory);
  F(vkCreateShaderModule); F(vkDestroyShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreatePipelineLayout); F(vkCreateComputePipelines);
  F(vkDestroyPipeline); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets); F(vkCreateCommandPool);
  F(vkAllocateCommandBuffers); F(vkResetCommandPool); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdBindPipeline);
  F(vkCmdBindDescriptorSets); F(vkCmdDispatch); F(vkCmdPipelineBarrier); F(vkQueueSubmit); F(vkQueueWaitIdle);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q);

  VkDescriptorType type[3] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER};
  VkDescriptorPoolSize ps[2] = {{type[0], 2}, {type[2], 1}}; VkDescriptorSetLayoutBinding lb[3]; VkBuffer b[3]; uint32_t *map[3];
  for (int i = 0; i < 3; i++) {
    lb[i] = (VkDescriptorSetLayoutBinding){i, type[i], 1, VK_SHADER_STAGE_COMPUTE_BIT, 0};
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = i == 1 ? THREADS * 4 : 1024, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b[i]));
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, b[i], &mr);
    uint32_t t = 0; while (!(mr.memoryTypeBits >> t & 1) || (mp.memoryTypes[t].propertyFlags & 6) != 6) t++;
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t}; VkDeviceMemory m;
    CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b[i], m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&map[i]));
  }
  uint32_t x = 1; for (int i = 0; i < 256; i++) { map[0][i] = x = x * 1664525 + 1013904223; map[2][i] = x = x * 1664525 + 1013904223; }
  VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 3, .pBindings = lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 2, .pPoolSizes = ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp));
  VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(d, &da, &ds));
  for (int i = 0; i < 3; i++) { VkDescriptorBufferInfo bi = {b[i], 0, VK_WHOLE_SIZE}; VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = i, .descriptorCount = 1, .descriptorType = type[i], .pBufferInfo = &bi}; vkUpdateDescriptorSets(d, 1, &w, 0, 0); }
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));

  for (int i = 2; i < c; i++) {
    current = strrchr(a[i], '/') ? strrchr(a[i], '/') + 1 : a[i];
    FILE *f = fopen(a[i], "rb"); if (!f) { printf("cannot open %s\nFAIL\n", a[i]); return 1; }
    fseek(f, 0, SEEK_END); long len = ftell(f); rewind(f); uint32_t *code = malloc(len); if (fread(code, 1, len, f) != (size_t)len) return 1; fclose(f);
    VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = len, .pCode = code}; VkShaderModule sm; CHECK(vkCreateShaderModule(d, &si, 0, &sm));
    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm, .pName = "main"}, .layout = pl};
    VkPipeline pipe; CHECK(vkCreateComputePipelines(d, 0, 1, &ci, 0, &pipe)); memset(map[1], 0, THREADS * 4);
    CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, 0); vkCmdDispatch(cb, THREADS / 32, 1, 1);
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, 0, 0, 0);
    CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
    uint64_t sum = 14695981039346656037ull; for (int t = 0; t < THREADS; t++) sum = (sum ^ map[1][t]) * 1099511628211ull;
    printf("%s %016llx\n", current, (unsigned long long)sum); vkDestroyPipeline(d, pipe, 0); vkDestroyShaderModule(d, sm, 0); free(code);
  }
  puts("OK"); _exit(0);
}
