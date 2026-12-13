// Draws a detailed pattern into an Android screen buffer with one driver and reads it back with the phone's own driver.
// Finds damage that solid colours hide, for example in compressed (AFBC) screen images.
// usage: imagetest <driver .so> [rounds]
// CPU=1 asks for a CPU readable, so uncompressed, image. MEM=1 does that and reads main memory with the CPU instead of the second driver, like the
// phone's display does: it finds frames that are still in the GPU's cache when the finished fence signals. DELAY=<ms> waits before reading back. DUMP=<file> saves the last image.
#define VK_USE_PLATFORM_ANDROID_KHR
#define VK_NO_PROTOTYPES
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
typedef struct { int version, numFds, numInts, data[]; } handle_t;
typedef struct { VkStructureType sType; const void *pNext; const handle_t *handle; int stride, format, usage; struct { uint64_t consumer, producer; } usage2; uint64_t usage3; AHardwareBuffer *ahb; } NativeBuffer;
enum { W = 1380, H = 628, SIZE = W * H * 4 };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\n", #x, r_); exit(1); } } while (0)
#define LIST(X) X(vkCreateImage) X(vkDestroyImage) X(vkGetDeviceQueue) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) X(vkBindBufferMemory) X(vkBindImageMemory) X(vkMapMemory) X(vkCreateSemaphore)
typedef struct { VkDevice d; VkQueue q; VkCommandBuffer cb; VkBuffer buf; unsigned char *px; VkPhysicalDeviceMemoryProperties mp; PFN_vkGetDeviceProcAddr gd;
#define X(n) PFN_##n n;
  LIST(X)
#undef X
} Drv;
static Drv open_driver(const char *path, const char **ext, int next) {
  Drv v; void *h = dlopen(path, RTLD_NOW); if (!h) { puts(dlerror()); exit(1); }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in;
  CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &v.mp);
  float q = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &q};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = next, .ppEnabledExtensionNames = ext};
  CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &v.d)); v.gd = (void *)gi(in, "vkGetDeviceProcAddr");
#define X(n) v.n = (PFN_##n)v.gd(v.d, #n);
  LIST(X)
#undef X
  v.vkGetDeviceQueue(v.d, 0, 0, &v.q); VkCommandPool cp; VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(v.vkCreateCommandPool(v.d, &pi, 0, &cp));
  VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; CHECK(v.vkAllocateCommandBuffers(v.d, &ca, &v.cb));
  VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = SIZE, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(v.vkCreateBuffer(v.d, &bi, 0, &v.buf));
  VkMemoryRequirements mr; v.vkGetBufferMemoryRequirements(v.d, v.buf, &mr); int t = 0; while (!((mr.memoryTypeBits >> t & 1) && (v.mp.memoryTypes[t].propertyFlags & 6) == 6)) t++;
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t}; VkDeviceMemory m; CHECK(v.vkAllocateMemory(v.d, &ma, 0, &m)); CHECK(v.vkBindBufferMemory(v.d, v.buf, m, 0)); CHECK(v.vkMapMemory(v.d, m, 0, VK_WHOLE_SIZE, 0, (void **)&v.px));
  return v;
}
static void barrier(Drv *v, VkImage im, VkImageLayout a, VkImageLayout b, int sa, int da, uint32_t sq, uint32_t dq) {
  VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = sa, .dstAccessMask = da, .oldLayout = a, .newLayout = b, .srcQueueFamilyIndex = sq, .dstQueueFamilyIndex = dq, .image = im, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
  v->vkCmdPipelineBarrier(v->cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &mb);
}
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int rounds = c > 2 ? atoi(a[2]) : 12;
  const char *e1[] = {"VK_ANDROID_native_buffer"}, *e2[] = {"VK_ANDROID_external_memory_android_hardware_buffer", "VK_EXT_queue_family_foreign"};
  Drv o = open_driver(a[1], e1, 1), s = open_driver("libvulkan.so", e2, 2);
  const handle_t *(*get)(AHardwareBuffer *) = (void *)dlsym(dlopen("libnativewindow.so", RTLD_NOW), "AHardwareBuffer_getNativeHandle");
  VkResult (*use)(VkDevice, VkFormat, VkImageUsageFlags, VkFlags, uint64_t *, uint64_t *) = (void *)o.gd(o.d, "vkGetSwapchainGrallocUsage2ANDROID");
  VkResult (*acq)(VkDevice, VkImage, int, VkSemaphore, VkFence) = (void *)o.gd(o.d, "vkAcquireImageANDROID");
  VkResult (*rel)(VkQueue, uint32_t, const VkSemaphore *, VkImage, int *) = (void *)o.gd(o.d, "vkQueueSignalReleaseImageANDROID");
  PFN_vkGetAndroidHardwareBufferPropertiesANDROID props = (void *)s.gd(s.d, "vkGetAndroidHardwareBufferPropertiesANDROID");
  VkImageUsageFlags iu = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; uint64_t con = 0, pro = 0; use(o.d, VK_FORMAT_R8G8B8A8_UNORM, iu, 0, &con, &pro);
  AHardwareBuffer_Desc ds = {W, H, 1, AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM, con | pro | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY | (getenv("CPU") || getenv("MEM") ? AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN : 0)}; AHardwareBuffer *b;
  CHECK(AHardwareBuffer_allocate(&ds, &b)); AHardwareBuffer_describe(b, &ds);
  NativeBuffer nb = {1000010000, 0, get(b), ds.stride, ds.format, (int)ds.usage, {con, pro}, ds.usage, b}; VkImage im, si;
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &nb, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = iu}; CHECK(o.vkCreateImage(o.d, &ci, 0, &im));
  VkExternalMemoryImageCreateInfo em = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID}; ci.pNext = &em; ci.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; CHECK(s.vkCreateImage(s.d, &ci, 0, &si));
  VkAndroidHardwareBufferPropertiesANDROID hp = {VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID}; CHECK(props(s.d, b, &hp));
  VkMemoryDedicatedAllocateInfo dd = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, .image = si}; VkImportAndroidHardwareBufferInfoANDROID ii = {VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID, &dd, b}; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &ii, hp.allocationSize, __builtin_ctz(hp.memoryTypeBits)}; VkDeviceMemory m; CHECK(s.vkAllocateMemory(s.d, &ma, 0, &m)); CHECK(s.vkBindImageMemory(s.d, si, m, 0));
  VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore s1, s2; o.vkCreateSemaphore(o.d, &sci, 0, &s1); o.vkCreateSemaphore(o.d, &sci, 0, &s2);
  VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VkBufferImageCopy cr = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {W, H, 1}}; VkPipelineStageFlags st = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  unsigned char *want = malloc(SIZE); long bad = 0; int badrounds = 0;
  for (int k = 0; k < rounds; k++) {
    unsigned seed = 1 + k; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { unsigned char *q = want + (y * W + x) * 4; seed = seed * 1103515245 + 12345; q[0] = x + k * 9; q[1] = y * 2 + (seed >> 28); q[2] = (x ^ y) + (seed >> 27 & 15); q[3] = 255; }
    memcpy(o.px, want, SIZE); CHECK(acq(o.d, im, -1, s1, VK_NULL_HANDLE)); o.vkBeginCommandBuffer(o.cb, &bi);
    barrier(&o, im, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, 0, 0); o.vkCmdCopyBufferToImage(o.cb, o.buf, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cr);
    barrier(&o, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0, 0, 0); o.vkEndCommandBuffer(o.cb);
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &s1, .pWaitDstStageMask = &st, .commandBufferCount = 1, .pCommandBuffers = &o.cb, .signalSemaphoreCount = 1, .pSignalSemaphores = &s2}; CHECK(o.vkQueueSubmit(o.q, 1, &su, 0));
    int fd = -1; CHECK(rel(o.q, 1, &s2, im, &fd)); if (fd >= 0) { struct pollfd pf = {fd, POLLIN}; if (poll(&pf, 1, 3000) != 1) puts("fence not signalled"); close(fd); }
    if (getenv("MEM")) { if (getenv("DELAY")) usleep(1000 * atoi(getenv("DELAY"))); void *cpu = 0; CHECK(AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, 0, &cpu)); long w = 0; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) w += memcmp((char *)cpu + (y * ds.stride + x) * 4, want + (y * W + x) * 4, 4) != 0; AHardwareBuffer_unlock(b, 0); bad += w; badrounds += w != 0; o.vkQueueWaitIdle(o.q); continue; }
    if (getenv("DELAY")) { o.vkQueueWaitIdle(o.q); usleep(1000 * atoi(getenv("DELAY"))); }
    memset(s.px, 0, SIZE); s.vkBeginCommandBuffer(s.cb, &bi); barrier(&s, si, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, VK_ACCESS_TRANSFER_READ_BIT, VK_QUEUE_FAMILY_FOREIGN_EXT, 0);
    s.vkCmdCopyImageToBuffer(s.cb, si, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s.buf, 1, &cr); barrier(&s, si, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_READ_BIT, 0, 0, VK_QUEUE_FAMILY_FOREIGN_EXT); s.vkEndCommandBuffer(s.cb);
    VkSubmitInfo s3 = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &s.cb}; CHECK(s.vkQueueSubmit(s.q, 1, &s3, 0)); CHECK(s.vkQueueWaitIdle(s.q)); o.vkQueueWaitIdle(o.q);
    long w = 0; for (int i = 0; i < W * H; i++) w += memcmp(s.px + i * 4, want + i * 4, 4) != 0; bad += w; badrounds += w != 0;
  }
  if (getenv("DUMP")) { FILE *f = fopen(getenv("DUMP"), "wb"); fwrite(s.px, 1, SIZE, f); fwrite(want, 1, SIZE, f); fclose(f); }
  printf("image stride %u: wrong pixels %ld of %ld, in %d of %d rounds\n%s\n", ds.stride, bad, (long)rounds * W * H, badrounds, rounds, bad ? "FAIL" : "OK"); _exit(bad != 0);
}
