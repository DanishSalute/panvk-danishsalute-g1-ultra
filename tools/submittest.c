// Submits many small command buffers per frame, as games do, and checks what every one of them wrote.
// usage: submittest <driver .so> [frames] [command buffers per frame] [submissions per frame]
// Each command buffer fills a buffer on the compute queue, copies it, clears an image in a render pass and copies that too, with
// values that change every frame. Command memory is recycled every frame while other frames still run, so a driver that skips a
// cache flush it needs shows old values. Prints the time per frame and the processor time spent in vkQueueSubmit.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SLOTS = 3, SIDE = 64, WORDS = 256, MAX_CMDS = 4096 };
static int frame = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (frame %d)\nFAIL\n", #x, r_, frame); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint32_t value(int f, int i) { return (uint32_t)f * 2654435761u + (uint32_t)i * 40503u + 1; }

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  int frames = c > 2 ? atoi(a[2]) : 300, cmds = c > 3 ? atoi(a[3]) : 30, subs = c > 4 ? atoi(a[4]) : 1;
  if (cmds > MAX_CMDS) cmds = MAX_CMDS;
  if (subs > cmds) subs = cmds;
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
  VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView);
  F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateCommandPool); F(vkResetCommandPool);
  F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdFillBuffer);
  F(vkCmdCopyBuffer); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkCreateFence);
  F(vkWaitForFences); F(vkResetFences);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q);

#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkImage im; VkImageView iv; VkMemoryRequirements mr; VkDeviceMemory m;
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R32_UINT, .extent = {SIDE, SIDE, 1},
    .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
  CHECK(vkCreateImage(d, &ci, 0, &im));
  vkGetImageMemoryRequirements(d, im, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)};
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im, m, 0));
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32_UINT, .subresourceRange = {1, 0, 1, 0, 1}};
  CHECK(vkCreateImageView(d, &vi, 0, &iv));
  // For each slot: a scratch buffer the GPU fills, and the results the processor reads, 2 x WORDS for each command buffer.
  VkBuffer tmp[SLOTS], out[SLOTS]; volatile uint32_t *px[SLOTS];
  for (int i = 0; i < SLOTS * 2; i++) {
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (VkDeviceSize)cmds * WORDS * 8, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer *b = i & 1 ? &out[i / 2] : &tmp[i / 2];
    CHECK(vkCreateBuffer(d, &bc, 0, b)); vkGetBufferMemoryRequirements(d, *b, &mr);
    ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, i & 1 ? 6 : 1);
    CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, *b, m, 0));
    if (i & 1) CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px[i / 2]));
  }
  VkCommandPool cp[SLOTS]; VkFence fe[SLOTS]; static VkCommandBuffer cb[SLOTS][MAX_CMDS];
  for (int i = 0; i < SLOTS; i++) {
    VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &cp[i]));
    VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp[i], .commandBufferCount = cmds}; CHECK(vkAllocateCommandBuffers(d, &ca, cb[i]));
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; CHECK(vkCreateFence(d, &fi, 0, &fe[i]));
  }

  double t0 = now(), submit = 0, record = 0; long bad = 0;
  for (frame = 0; frame < frames + SLOTS; frame++) {
    int s = frame % SLOTS;
    if (frame >= SLOTS) {
      CHECK(vkWaitForFences(d, 1, &fe[s], 1, 20000000000ull)); CHECK(vkResetFences(d, 1, &fe[s]));
      for (int i = 0; i < cmds; i++)
        for (int w = 0; w < WORDS * 2; w++)
          if (px[s][i * WORDS * 2 + w] != value(frame - SLOTS, i) + (w >= WORDS) && !bad++)
            printf("frame %d, command buffer %d, %s word %d: 0x%x, expected 0x%x\n", frame - SLOTS, i, w < WORDS ? "fill" : "image", w % WORDS, px[s][i * WORDS * 2 + w], value(frame - SLOTS, i) + (w >= WORDS));
    }
    if (frame >= frames) continue;
    double t1 = now(); CHECK(vkResetCommandPool(d, cp[s], 0));
    for (int i = 0; i < cmds; i++) {
      VkCommandBuffer b = cb[s][i]; VkDeviceSize off = (VkDeviceSize)i * WORDS * 8;
      VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; CHECK(vkBeginCommandBuffer(b, &bi));
      vkCmdFillBuffer(b, tmp[s], off, WORDS * 4, value(frame, i));
      VkMemoryBarrier rw = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
      vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &rw, 0, 0, 0, 0);
      VkBufferCopy bcp = {off, off, WORDS * 4}; vkCmdCopyBuffer(b, tmp[s], out[s], 1, &bcp);
      VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .image = im, .subresourceRange = {1, 0, 1, 0, 1}};
      vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkRenderingAttachmentInfo at = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv, .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue.color.uint32 = {value(frame, i) + 1}};
      VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {SIDE, SIDE}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &at}; vkCmdBeginRendering(b, &ri); vkCmdEndRendering(b);
      ib.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; ib.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkBufferImageCopy ic2 = {.bufferOffset = off + WORDS * 4, .imageSubresource = {1, 0, 0, 1}, .imageExtent = {SIDE, WORDS / SIDE, 1}}; vkCmdCopyImageToBuffer(b, im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out[s], 1, &ic2);
      if (i == cmds - 1) {
        VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
        vkCmdPipelineBarrier(b, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
      }
      CHECK(vkEndCommandBuffer(b));
    }
    double t2 = now(); record += t2 - t1;
    for (int i = 0, done = 0; i < subs; i++) {
      int count = (cmds - done) / (subs - i);
      VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = count, .pCommandBuffers = cb[s] + done};
      CHECK(vkQueueSubmit(q, 1, &si, i == subs - 1 ? fe[s] : 0)); done += count;
    }
    submit += now() - t2;
  }
  printf("%d command buffers in %d submissions: %.2f ms per frame, recording %.2f ms, vkQueueSubmit %.2f ms, %ld wrong words\n%s\n",
         cmds, subs, (now() - t0) / frames, record / frames, submit / frames, bad, bad ? "FAIL" : "OK");
  return bad != 0;
}
