// Draws a pattern into an Android screen image, hands it over like an app does, and reads main memory the moment the finished fence
// signals. The phone's display does the same. Pixels still in the GPU's cache at that point are wrong on the screen but right in screenshots.
// usage: displaytest <driver .so> [rounds]
// END=<n> picks how the app announces that it is done: 0 colour write to nothing, 1 the same with bottom of pipe, 2 general memory write,
// 3 a render pass that ends in the present layout, 4 not at all. DELAY=<ms> waits before reading.
// RAW=1 uses the compressed format apps normally get. It cannot be decoded here, so the raw memory is compared with itself 100 ms later.
#define VK_USE_PLATFORM_ANDROID_KHR
#define VK_NO_PROTOTYPES
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <linux/dma-buf.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
typedef struct { int version, numFds, numInts, data[]; } handle_t;
typedef struct { VkStructureType sType; const void *pNext; const handle_t *handle; int stride, format, usage; struct { uint64_t consumer, producer; } usage2; uint64_t usage3; AHardwareBuffer *ahb; } NativeBuffer;
enum { W = 1256, H = 2760, GX = 8, GY = 15 };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static void colour(int k, int x, int y, unsigned char *c) { unsigned v = (k * 7919u + x * 104729u + y * 1299709u) * 2654435761u; c[0] = v >> 8; c[1] = v >> 16; c[2] = v >> 24; c[3] = 255; }
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 30, end = getenv("END") ? atoi(getenv("END")) : 0, raw = getenv("RAW") != 0;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; } PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); float pr = 1; const char *ext = "VK_ANDROID_native_buffer";
  VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 1, .ppEnabledExtensionNames = &ext}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkCreateImageView); F(vkCreateRenderPass); F(vkCreateFramebuffer); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdBeginRenderPass); F(vkCmdEndRenderPass); F(vkCmdClearAttachments); F(vkCmdPipelineBarrier); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCreateSemaphore);
  const handle_t *(*get)(AHardwareBuffer *) = (void *)dlsym(dlopen("libnativewindow.so", RTLD_NOW), "AHardwareBuffer_getNativeHandle");
  VkResult (*use)(VkDevice, VkFormat, VkImageUsageFlags, VkFlags, uint64_t *, uint64_t *) = (void *)gd(d, "vkGetSwapchainGrallocUsage2ANDROID"); VkResult (*acq)(VkDevice, VkImage, int, VkSemaphore, VkFence) = (void *)gd(d, "vkAcquireImageANDROID"); VkResult (*rel)(VkQueue, uint32_t, const VkSemaphore *, VkImage, int *) = (void *)gd(d, "vkQueueSignalReleaseImageANDROID");
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkImageUsageFlags iu = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; uint64_t con = 0, pro = 0; use(d, VK_FORMAT_R8G8B8A8_UNORM, iu, 0, &con, &pro);
  AHardwareBuffer_Desc ds = {W, H, 1, AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM, con | pro | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY | (raw ? 0 : AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN)}; AHardwareBuffer *b; CHECK(AHardwareBuffer_allocate(&ds, &b)); AHardwareBuffer_describe(b, &ds);
  NativeBuffer nb = {1000010000, 0, get(b), ds.stride, ds.format, (int)ds.usage, {con, pro}, ds.usage, b}; VkImage im; VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &nb, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = iu}; CHECK(vkCreateImage(d, &ci, 0, &im));
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .subresourceRange = {1, 0, 1, 0, 1}}; VkImageView iv; CHECK(vkCreateImageView(d, &vi, 0, &iv));
  VkAttachmentDescription ad = {.format = VK_FORMAT_R8G8B8A8_UNORM, .samples = 1, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .finalLayout = end == 3 ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}; VkAttachmentReference ar = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}; VkSubpassDescription sd = {.colorAttachmentCount = 1, .pColorAttachments = &ar};
  VkRenderPassCreateInfo rc = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ad, .subpassCount = 1, .pSubpasses = &sd}; VkRenderPass rp; CHECK(vkCreateRenderPass(d, &rc, 0, &rp)); VkFramebufferCreateInfo fc = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = rp, .attachmentCount = 1, .pAttachments = &iv, .width = W, .height = H, .layers = 1}; VkFramebuffer fb; CHECK(vkCreateFramebuffer(d, &fc, 0, &fb));
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBuffer cb; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca, &cb)); VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore s1, s2; vkCreateSemaphore(d, &si, 0, &s1); vkCreateSemaphore(d, &si, 0, &s2);
  char *mem[4] = {0}, *copy[4] = {0}; size_t len[4] = {0}; int nfd = nb.handle->numFds > 4 ? 4 : nb.handle->numFds; if (raw) for (int i = 0; i < nfd; i++) { off_t l = lseek(nb.handle->data[i], 0, SEEK_END); if (l < W * H) continue; void *m = mmap(0, l, PROT_READ, MAP_SHARED, nb.handle->data[i], 0); if (m == MAP_FAILED) continue; mem[i] = m; len[i] = l; copy[i] = malloc(l); } if (raw && !len[0] && !len[1] && !len[2]) { puts("cannot map the image\nFAIL"); _exit(1); }
  long bad = 0; int badrounds = 0; for (int k = 0; k < rounds; k++) {
    CHECK(acq(d, im, -1, s1, VK_NULL_HANDLE)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cb, &bi); VkClearValue cv = {0}; VkRenderPassBeginInfo rb = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = rp, .framebuffer = fb, .renderArea = {{0, 0}, {W, H}}, .clearValueCount = 1, .pClearValues = &cv}; vkCmdBeginRenderPass(cb, &rb, VK_SUBPASS_CONTENTS_INLINE);
    for (int y = 0; y < GY; y++) for (int x = 0; x < GX; x++) { unsigned char o[4]; colour(k, x, y, o); VkClearAttachment at = {1, 0, {.color.float32 = {o[0] / 255.f, o[1] / 255.f, o[2] / 255.f, 1}}}; VkClearRect r = {{{x * W / GX, y * H / GY}, {W / GX, H / GY}}, 0, 1}; vkCmdClearAttachments(cb, 1, &at, 1, &r); }
    vkCmdEndRenderPass(cb);
    if (end < 3) { VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = end == 2 ? VK_ACCESS_MEMORY_WRITE_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = end == 2 ? VK_ACCESS_MEMORY_READ_BIT : 0, .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, .image = im, .subresourceRange = {1, 0, 1, 0, 1}}; int st = end == 2 ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; vkCmdPipelineBarrier(cb, st, end == 1 ? VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : end == 2 ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : st, 0, 0, 0, 0, 0, 1, &mb); }
    CHECK(vkEndCommandBuffer(cb)); VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &s1, .pWaitDstStageMask = &st, .commandBufferCount = 1, .pCommandBuffers = &cb, .signalSemaphoreCount = 1, .pSignalSemaphores = &s2}; CHECK(vkQueueSubmit(q, 1, &su, 0));
    int fd = -1; CHECK(rel(q, 1, &s2, im, &fd)); if (fd >= 0) { struct pollfd pf = {fd, POLLIN}; if (poll(&pf, 1, 3000) != 1) puts("fence not signalled"); close(fd); } if (getenv("DELAY")) usleep(1000 * atoi(getenv("DELAY")));
    if (raw) { long w = 0; for (int pass = 0; pass < 2; pass++) { if (pass) { vkQueueWaitIdle(q); usleep(100000); } for (int i = 0; i < nfd; i++) if (len[i]) { struct dma_buf_sync s = {DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ}; ioctl(nb.handle->data[i], DMA_BUF_IOCTL_SYNC, &s); if (!pass) memcpy(copy[i], mem[i], len[i]); else for (size_t x = 0; x < len[i]; x += 64) w += memcmp(copy[i] + x, mem[i] + x, 64) ? 16 : 0; s.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ; ioctl(nb.handle->data[i], DMA_BUF_IOCTL_SYNC, &s); } } bad += w; badrounds += w != 0; continue; }
    void *cpu = 0; CHECK(AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, 0, &cpu)); long w = 0; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { unsigned char o[4]; colour(k, x * GX / W, y * GY / H, o); w += memcmp((char *)cpu + (y * ds.stride + x) * 4, o, 4) != 0; } AHardwareBuffer_unlock(b, 0); bad += w; badrounds += w != 0; vkQueueWaitIdle(q);
  }
  printf("END=%d: wrong pixels %.1f %%, in %d of %d frames\n%s\n", end, 100.0 * bad / rounds / W / H, badrounds, rounds, bad ? "FAIL" : "OK"); _exit(bad != 0);
}
