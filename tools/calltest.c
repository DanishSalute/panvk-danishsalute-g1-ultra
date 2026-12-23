// Measures what single Vulkan calls cost the processor, everything besides draws. Draws are measured by recordtest.c.
// usage: calltest <driver .so | libvulkan.so> [rounds]    Prints nanoseconds per call, the fastest and the middle round.
// Compare a driver with the phone's own one, and bind it to one core: taskset 80 ./calltest ...
// Recorded commands are never sent to the GPU, except in the lines about submits. The last lines show how fast the processor writes to and reads from
// mapped memory, in GB/s: slow reading means that the memory is not cached.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>
enum { N = 256, SIDE = 256, MB = 1 << 20 };
#define CHECK(x) do { VkResult r_ = (x); if (r_) { printf("%s: error %d\n", #x, r_); return 1; } } while (0)
#define F(f) PFN_##f f = (PFN_##f)gd(d, #f); if (!f) { puts("missing " #f); return 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static int order(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return (x > y) - (x < y); }
static double v[1000];
// SETUP and AFTER are not timed. BODY runs `count` times, with i as the number.
#define TEST(name, count, SETUP, BODY, AFTER) do { for (int r = 0; r < rounds; r++) { SETUP; double t_ = now(); for (int i = 0; i < (count); i++) { BODY; } v[r] = (now() - t_) / (count); AFTER; } \
  qsort(v, rounds, sizeof *v, order); printf("%-44s fastest %9.0f ns, middle %9.0f ns\n", name, v[0], v[rounds / 2]); } while (0)
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 40; if (rounds < 1 || rounds > 1000) rounds = 40;
  void *h = c > 1 ? dlopen(a[1], RTLD_NOW) : 0; if (!h) { puts("cannot open the driver"); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr"); if (!gi) { puts("not a driver"); return 1; }
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .timelineSemaphore = 1}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &f12, .dynamicRendering = 1, .synchronization2 = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkFreeMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkDestroyImageView); F(vkDestroyImage);
  F(vkCreateBuffer); F(vkDestroyBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkUnmapMemory); F(vkFlushMappedMemoryRanges); F(vkCreateSampler); F(vkDestroySampler);
  F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkResetCommandPool); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdPipelineBarrier2); F(vkCmdBeginRendering); F(vkCmdEndRendering);
  F(vkCmdCopyBuffer); F(vkCmdUpdateBuffer); F(vkCmdCopyBufferToImage); F(vkCreateDescriptorSetLayout); F(vkCreateDescriptorPool); F(vkResetDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets);
  F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCreateFence); F(vkResetFences); F(vkGetFenceStatus); F(vkWaitForFences); F(vkCreateSemaphore); F(vkGetSemaphoreCounterValue); F(vkSignalSemaphore);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; uint32_t host = 0; while (host < mp.memoryTypeCount && (mp.memoryTypes[host].propertyFlags & 6) != 6) host++; if (host == mp.memoryTypeCount) { puts("no host memory"); return 1; }
  // one buffer, one image
  VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = MB, .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT}; VkBuffer b; CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = host}; VkDeviceMemory bm, m; CHECK(vkAllocateMemory(d, &ma, 0, &bm)); CHECK(vkBindBufferMemory(d, b, bm, 0));
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
  VkImage im, tmp; CHECK(vkCreateImage(d, &ci, 0, &im)); vkGetImageMemoryRequirements(d, im, &mr); uint32_t ty = 0; while (!(mr.memoryTypeBits >> ty & 1)) ty++; VkMemoryAllocateInfo ia = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = ty}; CHECK(vkAllocateMemory(d, &ia, 0, &m)); CHECK(vkBindImageMemory(d, im, m, 0));
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = ci.format, .subresourceRange = {1, 0, 1, 0, 1}}; VkImageView iv, w[N]; CHECK(vkCreateImageView(d, &vi, 0, &iv));
  VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = 1, .minFilter = 1}; VkSampler sm, sp[N]; CHECK(vkCreateSampler(d, &si, 0, &sm));
  VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp, cp2; CHECK(vkCreateCommandPool(d, &pi, 0, &cp)); CHECK(vkCreateCommandPool(d, &pi, 0, &cp2));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb, e[N]; CHECK(vkAllocateCommandBuffers(d, &ca, &cb)); ca.commandPool = cp2; ca.commandBufferCount = N; CHECK(vkAllocateCommandBuffers(d, &ca, e));
  VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
#define OPEN vkResetCommandPool(d, cp, 0); vkBeginCommandBuffer(cb, &bi)
#define SHUT vkEndCommandBuffer(cb)
  TEST("command buffer, begin and end", N, vkResetCommandPool(d, cp2, 0), vkBeginCommandBuffer(e[i], &bi); vkEndCommandBuffer(e[i]), );
  TEST("command pool reset after 256 buffers", 1, for (int k = 0; k < N; k++) { vkBeginCommandBuffer(e[k], &bi); vkEndCommandBuffer(e[k]); }, vkResetCommandPool(d, cp2, 0), );
  VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_SHADER_READ_BIT};
  TEST("memory barrier, compute to vertex and pixels", N, OPEN, vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &mb, 0, 0, 0, 0), SHUT);
  VkImageMemoryBarrier2 ib[8]; for (int i = 0; i < 8; i++) ib[i] = (VkImageMemoryBarrier2){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, .srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, .dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, .dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_GENERAL, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im, .subresourceRange = {1, 0, 1, 0, 1}};
  VkDependencyInfo de = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = ib}; TEST("image barrier, 1 image", N, OPEN, vkCmdPipelineBarrier2(cb, &de), SHUT); de.imageMemoryBarrierCount = 8; TEST("image barrier, 8 images", N, OPEN, vkCmdPipelineBarrier2(cb, &de), SHUT);
  VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {SIDE, SIDE}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra};
  TEST("render pass with a clear, no draw", N, OPEN, vkCmdBeginRendering(cb, &ri); vkCmdEndRendering(cb), SHUT); ra.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; TEST("render pass that loads, no draw", N, OPEN, vkCmdBeginRendering(cb, &ri); vkCmdEndRendering(cb), SHUT);
  VkBufferCopy bo = {0, MB / 2, 4096}; TEST("copy buffer, 4 KB", N, OPEN, vkCmdCopyBuffer(cb, b, b, 1, &bo), SHUT); uint8_t data[256] = {0}; TEST("update buffer, 256 bytes", N, OPEN, vkCmdUpdateBuffer(cb, b, i * 256, 256, data), SHUT);
  VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {64, 64, 1}}; TEST("copy buffer to image, 64 x 64", N, OPEN, vkCmdCopyBufferToImage(cb, b, im, VK_IMAGE_LAYOUT_GENERAL, 1, &co), SHUT);
  // descriptors: 4 uniform buffers and 8 textures per set, about what a game uses
  VkDescriptorSetLayoutBinding lb[2] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4, VK_SHADER_STAGE_ALL}, {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8, VK_SHADER_STAGE_ALL}}; VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 2, .pBindings = lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4 * N}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8 * N}}; VkDescriptorPoolCreateInfo pc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = N, .poolSizeCount = 2, .pPoolSizes = ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &pc, 0, &dp));
  VkDescriptorSet ds[N]; VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; int bad = 0;
  TEST("descriptor set, allocate", N, vkResetDescriptorPool(d, dp, 0), bad |= vkAllocateDescriptorSets(d, &da, &ds[i]), ); if (bad) { puts("cannot allocate descriptor sets"); return 1; } TEST("descriptor pool reset with 256 sets", 1, , vkResetDescriptorPool(d, dp, 0), for (int k = 0; k < N; k++) bad |= vkAllocateDescriptorSets(d, &da, &ds[k])); if (bad) { puts("cannot allocate descriptor sets"); return 1; }
  VkDescriptorBufferInfo ub[4]; VkDescriptorImageInfo ti[8]; for (int i = 0; i < 4; i++) ub[i] = (VkDescriptorBufferInfo){b, i * 1024, 1024}; for (int i = 0; i < 8; i++) ti[i] = (VkDescriptorImageInfo){sm, iv, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet wr[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .descriptorCount = 4, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .pBufferInfo = ub}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 1, .descriptorCount = 8, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = ti}};
  TEST("descriptor update, 4 uniform buffers", N, , wr[0].dstSet = ds[i]; vkUpdateDescriptorSets(d, 1, wr, 0, 0), ); TEST("descriptor update, 8 textures", N, , wr[1].dstSet = ds[i]; vkUpdateDescriptorSets(d, 1, wr + 1, 0, 0), );
  // objects
  VkBuffer bb[N]; TEST("buffer, create", N, , bad |= vkCreateBuffer(d, &bc, 0, &bb[i]), for (int k = 0; k < N; k++) vkDestroyBuffer(d, bb[k], 0)); TEST("image view, create", N, , bad |= vkCreateImageView(d, &vi, 0, &w[i]), for (int k = 0; k < N; k++) vkDestroyImageView(d, w[k], 0)); TEST("sampler, create", N, , bad |= vkCreateSampler(d, &si, 0, &sp[i]), for (int k = 0; k < N; k++) vkDestroySampler(d, sp[k], 0));
  TEST("image, create and destroy", 16, , bad |= vkCreateImage(d, &ci, 0, &tmp); vkDestroyImage(d, tmp, 0), ); if (bad) { puts("cannot create objects"); return 1; }
  VkDeviceMemory t[16]; static const int size[3] = {65536, 4 * MB, 64 * MB}; for (int s = 0; s < 3; s++) { char nm[64]; int k = s == 2 ? 2 : 16; ma.allocationSize = size[s]; snprintf(nm, sizeof nm, "memory, allocate %d KB", size[s] / 1024); TEST(nm, k, , bad |= vkAllocateMemory(d, &ma, 0, &t[i]), for (int j = 0; j < k; j++) vkFreeMemory(d, t[j], 0)); snprintf(nm, sizeof nm, "memory, free %d KB", size[s] / 1024); TEST(nm, k, for (int j = 0; j < k; j++) bad |= vkAllocateMemory(d, &ma, 0, &t[j]), vkFreeMemory(d, t[i], 0), ); if (bad) { puts("out of memory"); return 1; } }
  // A driver may hand out memory late, on the first use. So these lines also write to every page, and give everything back.
  void *x; for (int s = 0; s < 3; s++) { char nm[64]; ma.allocationSize = size[s]; snprintf(nm, sizeof nm, "memory, allocate, use and free %d KB", size[s] / 1024); TEST(nm, 1, , if (vkAllocateMemory(d, &ma, 0, &t[0]) || vkMapMemory(d, t[0], 0, VK_WHOLE_SIZE, 0, &x)) bad = 1; else { for (int j = 0; j < size[s]; j += 4096) ((volatile uint8_t *)x)[j] = 1; vkUnmapMemory(d, t[0]); vkFreeMemory(d, t[0], 0); }, ); if (bad) { puts("out of memory"); return 1; } }
  TEST("memory, map and unmap", N, , bad |= vkMapMemory(d, bm, 0, VK_WHOLE_SIZE, 0, &x); vkUnmapMemory(d, bm), ); CHECK(vkMapMemory(d, bm, 0, VK_WHOLE_SIZE, 0, &x)); VkMappedMemoryRange mm = {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, .memory = bm, .size = 65536}; TEST("memory, flush 64 KB", N, , vkFlushMappedMemoryRanges(d, 1, &mm), );
  // submits
  VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fe; CHECK(vkCreateFence(d, &fi, 0, &fe)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; ra.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  TEST("submit of one small pass, the call alone", 1, OPEN; vkCmdBeginRendering(cb, &ri); vkCmdEndRendering(cb); SHUT, bad |= vkQueueSubmit(q, 1, &su, fe), bad |= vkWaitForFences(d, 1, &fe, 1, 1000000000); vkResetFences(d, 1, &fe)); TEST("the same until the fence is seen", 1, OPEN; vkCmdBeginRendering(cb, &ri); vkCmdEndRendering(cb); SHUT, bad |= vkQueueSubmit(q, 1, &su, fe); bad |= vkWaitForFences(d, 1, &fe, 1, 1000000000), vkResetFences(d, 1, &fe));
  if (bad) { puts("submit failed"); return 1; } TEST("fence status", N, , vkGetFenceStatus(d, fe), ); VkSemaphoreTypeCreateInfo tc = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE}; VkSemaphoreCreateInfo sc = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &tc}; VkSemaphore se; CHECK(vkCreateSemaphore(d, &sc, 0, &se)); uint64_t val = 0; TEST("timeline semaphore, read", N, , vkGetSemaphoreCounterValue(d, se, &val), );
  VkSemaphoreSignalInfo sg = {VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO, .semaphore = se}; TEST("timeline semaphore, signal", 64, , sg.value++; bad |= vkSignalSemaphore(d, &sg), );
  // mapped memory, every type the processor can see
  static uint8_t own[4 * MB]; memset(own, 1, sizeof own); for (uint32_t k = 0; k < mp.memoryTypeCount; k++) { if (!(mp.memoryTypes[k].propertyFlags & 2)) continue; ma.allocationSize = sizeof own; ma.memoryTypeIndex = k; if (vkAllocateMemory(d, &ma, 0, &m)) continue; if (vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, &x)) { vkFreeMemory(d, m, 0); continue; } memset(x, 1, sizeof own); double wt = 1e30, rt = 1e30;
    for (int r = 0; r < 5; r++) { double s = now(); memcpy(x, own, sizeof own); s = now() - s; if (s < wt) wt = s; s = now(); memcpy(own, x, sizeof own); s = now() - s; if (s < rt) rt = s; } printf("memory type %u, flags 0x%x: write %.1f GB/s, read %.1f GB/s\n", k, mp.memoryTypes[k].propertyFlags, sizeof own / wt, sizeof own / rt); vkUnmapMemory(d, m); vkFreeMemory(d, m, 0); }
  vkQueueWaitIdle(q); puts(bad ? "FAILED" : "OK"); return bad;
}
