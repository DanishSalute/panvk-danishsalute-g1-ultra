// Creates and destroys every kind of object many times and checks that the memory of the process stops growing.
// usage: leaktest <driver .so> [rounds] [kB a kind may grow per 100 rounds]
// VmRSS contains the GPU memory that the kernel driver holds for the process, also when nothing maps it any more.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <malloc.h>
#include <vulkan/vulkan.h>
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static long rss(void) { char l[128]; long v = 0; mallopt(M_PURGE, 0); FILE *f = fopen("/proc/self/status", "r"); while (fgets(l, 128, f)) if (!strncmp(l, "VmRSS:", 6)) v = atol(l + 6); fclose(f); return v; }

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  int rounds = c > 2 ? atoi(a[2]) : 200, limit = c > 3 ? atoi(a[3]) : 256, bad = 0;
  void *h = dlopen(a[1], RTLD_NOW);
  if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p;
  ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp;
  ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1;
  VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
  PFN_vkCreateDevice createDevice = (void *)gi(in, "vkCreateDevice");
  VkDevice d; CHECK(createDevice(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkDestroyImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkFreeMemory);
  F(vkBindImageMemory); F(vkCreateImageView); F(vkDestroyImageView); F(vkCreateBuffer); F(vkDestroyBuffer); F(vkGetBufferMemoryRequirements);
  F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateCommandPool); F(vkDestroyCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer);
  F(vkEndCommandBuffer); F(vkCmdFillBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkQueueSubmit);
  F(vkQueueWaitIdle); F(vkDestroyDevice); F(vkCreateDescriptorSetLayout); F(vkDestroyDescriptorSetLayout); F(vkCreateDescriptorPool);
  F(vkDestroyDescriptorPool); F(vkAllocateDescriptorSets); F(vkCreateSampler); F(vkDestroySampler); F(vkCreateFence); F(vkDestroyFence);
  F(vkCreateSemaphore); F(vkDestroySemaphore); F(vkCreateEvent); F(vkDestroyEvent); F(vkCreateQueryPool); F(vkDestroyQueryPool);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q);

  // A buffer and an image that stay, for the work in command buffers
  VkBuffer fb; VkMemoryRequirements mr; VkDeviceMemory m; VkImage im; VkImageView iv;
  VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 1 << 20, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
  CHECK(vkCreateBuffer(d, &bc, 0, &fb)); vkGetBufferMemoryRequirements(d, fb, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size};
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, fb, m, 0));
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {512, 512, 1},
    .mipLevels = 4, .arrayLayers = 2, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = ci.format, .subresourceRange = {1, 0, 1, 0, 1}};
  CHECK(vkCreateImage(d, &ci, 0, &im)); vkGetImageMemoryRequirements(d, im, &mr); ma.allocationSize = mr.size;
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im, m, 0)); vi.image = im; CHECK(vkCreateImageView(d, &vi, 0, &iv));

  static const char *names[] = {"memory, each type", "mapped memory", "buffer and image", "command pool, not submitted", "command pool, submitted", "big command buffer",
                                "descriptor pool", "sampler, fence, semaphore, event", "query pool", "device"};
  for (int kind = 0; kind < 10; kind++) {
    long start = 0; int count = kind == 9 ? rounds / 10 : rounds, warm = count / 4;
    for (int r = 0; r < count + warm; r++) {
      if (r == warm) start = rss();
      if (kind == 0 || kind == 1) {
        ma.allocationSize = (r % 7 + 1) << 17; ma.memoryTypeIndex = r % mp.memoryTypeCount;
        int map = mp.memoryTypes[ma.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        CHECK(vkAllocateMemory(d, &ma, 0, &m));
        if (kind == 1 && map) { void *x; CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, &x)); memset(x, r, ma.allocationSize); }
        vkFreeMemory(d, m, 0);
      } else if (kind == 2) {
        VkImage i2; VkImageView v2; VkBuffer b2; CHECK(vkCreateImage(d, &ci, 0, &i2)); CHECK(vkCreateBuffer(d, &bc, 0, &b2));
        vkGetImageMemoryRequirements(d, i2, &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = 0;
        CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, i2, m, 0));
        vi.image = i2; CHECK(vkCreateImageView(d, &vi, 0, &v2));
        vkDestroyImageView(d, v2, 0); vkDestroyImage(d, i2, 0); vkDestroyBuffer(d, b2, 0); vkFreeMemory(d, m, 0);
      } else if (kind >= 3 && kind <= 5) {
        VkCommandPool cp; VkCommandBuffer cb[4]; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
        VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 4}; CHECK(vkAllocateCommandBuffers(d, &ca, cb));
        for (int i = 0; i < 4; i++) {
          VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb[i], &bi));
          for (int k = 0; k < (kind == 5 ? 200 : 2); k++) {
            vkCmdFillBuffer(cb[i], fb, 0, 4096, k);
            VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
              .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .image = im, .subresourceRange = {1, 0, 1, 0, 1}};
            vkCmdPipelineBarrier(cb[i], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, 0, 0, 0, 1, &ib);
            VkRenderingAttachmentInfo at = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv, .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
            VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {64, 64}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &at};
            vkCmdBeginRendering(cb[i], &ri); vkCmdEndRendering(cb[i]);
          }
          CHECK(vkEndCommandBuffer(cb[i]));
        }
        if (kind > 3) { VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 4, .pCommandBuffers = cb}; CHECK(vkQueueSubmit(q, 1, &si, 0)); CHECK(vkQueueWaitIdle(q)); }
        vkDestroyCommandPool(d, cp, 0);
      } else if (kind == 6) {
        VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8, VK_SHADER_STAGE_ALL}; VkDescriptorSetLayout sl; VkDescriptorPool dp; VkDescriptorSet ds;
        VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb}; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8 * 500};
        VkDescriptorPoolCreateInfo pc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 500, .poolSizeCount = 1, .pPoolSizes = &ps}; CHECK(vkCreateDescriptorPool(d, &pc, 0, &dp));
        VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl};
        for (int i = 0; i < 100; i++) CHECK(vkAllocateDescriptorSets(d, &da, &ds));
        vkDestroyDescriptorPool(d, dp, 0); vkDestroyDescriptorSetLayout(d, sl, 0);
      } else if (kind == 7) {
        for (int i = 0; i < 50; i++) {
          VkSampler s; VkFence f; VkSemaphore e; VkEvent v;
          VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .maxLod = i}; VkFenceCreateInfo fc = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
          VkSemaphoreCreateInfo ec = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkEventCreateInfo vc = {VK_STRUCTURE_TYPE_EVENT_CREATE_INFO};
          CHECK(vkCreateSampler(d, &sc, 0, &s)); CHECK(vkCreateFence(d, &fc, 0, &f)); CHECK(vkCreateSemaphore(d, &ec, 0, &e)); CHECK(vkCreateEvent(d, &vc, 0, &v));
          vkDestroySampler(d, s, 0); vkDestroyFence(d, f, 0); vkDestroySemaphore(d, e, 0); vkDestroyEvent(d, v, 0);
        }
      } else if (kind == 8) {
        VkQueryPool qp; VkQueryPoolCreateInfo qc = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = r & 1 ? VK_QUERY_TYPE_OCCLUSION : VK_QUERY_TYPE_TIMESTAMP, .queryCount = 5000};
        CHECK(vkCreateQueryPool(d, &qc, 0, &qp)); vkDestroyQueryPool(d, qp, 0);
      } else {
        VkDevice d2; CHECK(createDevice(p, &di, 0, &d2)); vkDestroyDevice(d2, 0);
      }
    }
    long grown = rss() - start, per = grown * 100 / count, over = per > limit;
    printf("  %-34s %8ld kB in %d rounds%s\n", names[kind], grown, count, over ? "   GROWS" : ""); bad += over;
  }
  puts(bad ? "FAIL" : "OK");
  return bad != 0;
}
