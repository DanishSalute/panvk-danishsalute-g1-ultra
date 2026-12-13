// Runs a swapchain-like loop without an app: 3 Android screen buffers, each frame waits for the fence that buffer was
// last handed back with, and nothing waits on the CPU except for frames more than 2 old. Finds fence stalls.
// usage: swaptest <driver .so> [frames] [clears per frame] [submits per frame] [CPU pause in ms]
// With more than one submit, the frame is split into a chain of submits joined by semaphores, each mixing compute work
// (buffer fills) with drawing. The pause lets the GPU run dry between frames, as games do. Finds lost wake-ups.
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
typedef struct { int version, numFds, numInts, data[]; } handle_t;
typedef struct { VkStructureType sType; const void *pNext; const handle_t *handle; int stride, format, usage; struct { uint64_t consumer, producer; } usage2; uint64_t usage3; AHardwareBuffer *ahb; } NativeBuffer;
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\n", #x, r_); return 1; } } while (0)
int main(int c, char **v) {
  setvbuf(stdout, 0, _IONBF, 0); int frames = c > 2 ? atoi(v[2]) : 120, clears = c > 3 ? atoi(v[3]) : 40, subs = c > 4 ? atoi(v[4]) : 1, pause = c > 5 ? atoi(v[5]) : 0;
  void *h = dlopen(v[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  const handle_t *(*get)(AHardwareBuffer *) = (void *)dlsym(dlopen("libnativewindow.so", RTLD_NOW), "AHardwareBuffer_getNativeHandle");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in;
  CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  float q = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &q}; const char *ext[] = {"VK_ANDROID_native_buffer"};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 1, .ppEnabledExtensionNames = ext}; VkDevice d;
  CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
#define D(n) PFN_##n n = (PFN_##n)gd(d, #n)
  D(vkCreateImage); D(vkGetDeviceQueue); D(vkCreateCommandPool); D(vkAllocateCommandBuffers); D(vkBeginCommandBuffer); D(vkEndCommandBuffer); D(vkCmdPipelineBarrier); D(vkCmdClearColorImage); D(vkQueueSubmit); D(vkCreateSemaphore); D(vkCreateFence); D(vkWaitForFences); D(vkResetFences); D(vkCreateBuffer); D(vkGetBufferMemoryRequirements); D(vkAllocateMemory); D(vkBindBufferMemory); D(vkCmdFillBuffer);
  VkResult (*use)(VkDevice, VkFormat, VkImageUsageFlags, VkFlags, uint64_t *, uint64_t *) = (void *)gd(d, "vkGetSwapchainGrallocUsage2ANDROID");
  VkResult (*acq)(VkDevice, VkImage, int, VkSemaphore, VkFence) = (void *)gd(d, "vkAcquireImageANDROID");
  VkResult (*rel)(VkQueue, uint32_t, const VkSemaphore *, VkImage, int *) = (void *)gd(d, "vkQueueSignalReleaseImageANDROID");
  VkImageUsageFlags iu = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; uint64_t con = 0, pro = 0; use(d, VK_FORMAT_R8G8B8A8_UNORM, iu, 0, &con, &pro);
  VkImage im[3]; int fd[3] = {-1, -1, -1};
  for (int i = 0; i < 3; i++) {
    AHardwareBuffer_Desc ds = {1380, 628, 1, AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM, con | pro | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY}; AHardwareBuffer *b;
    CHECK(AHardwareBuffer_allocate(&ds, &b)); AHardwareBuffer_describe(b, &ds);
    NativeBuffer nb = {1000010000, 0, get(b), ds.stride, ds.format, (int)ds.usage, {con, pro}, ds.usage, b};
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &nb, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {1380, 628, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = iu};
    CHECK(vkCreateImage(d, &ci, 0, &im[i]));
  }
  VkQueue qu; vkGetDeviceQueue(d, 0, 0, &qu); VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; VkCommandPool cp; vkCreateCommandPool(d, &pi, 0, &cp);
  enum { MAX = 8 }; if (subs > MAX) subs = MAX; VkCommandBuffer cb[2][MAX]; VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 2 * MAX}; vkAllocateCommandBuffers(d, &cai, cb[0]);
  VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 1 << 20, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; VkBuffer bu; vkCreateBuffer(d, &bci, 0, &bu); VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, bu, &mr);
  VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = __builtin_ctz(mr.memoryTypeBits)}; VkDeviceMemory me; CHECK(vkAllocateMemory(d, &mai, 0, &me)); vkBindBufferMemory(d, bu, me, 0);
  VkSemaphore s1[2][MAX + 1]; VkFence fe[2]; VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
  for (int i = 0; i < 2; i++) { for (int j = 0; j <= MAX; j++) vkCreateSemaphore(d, &si, 0, &s1[i][j]); vkCreateFence(d, &fi, 0, &fe[i]); }
  double start = ms(), last = start, worst = 0; int slow = 0;
  for (int k = 0; k < frames; k++) {
    int f = k % 2, i = k % 3; CHECK(vkWaitForFences(d, 1, &fe[f], 1, 5000000000ull)); vkResetFences(d, 1, &fe[f]);
    CHECK(acq(d, im[i], fd[i], s1[f][0], VK_NULL_HANDLE)); fd[i] = -1; int first = 1;
    for (int u = 0; u < subs; u++) {
      VkCommandBuffer cm = cb[f][u]; VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cm, &bi); VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      for (int j = 0; j < clears / subs; j++) {
        if (subs > 1) vkCmdFillBuffer(cm, bu, 0, VK_WHOLE_SIZE, j);
        VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = first ? 0 : VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .oldLayout = first ? 0 : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, .image = im[i], .subresourceRange = rg}; first = 0;
        VkMemoryBarrier gb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT};
        vkCmdPipelineBarrier(cm, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &gb, 0, 0, 1, &mb); VkClearColorValue col = {{j / 64.f, 0, 1, 1}}; vkCmdClearColorImage(cm, im[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &rg);
      }
      vkEndCommandBuffer(cm); VkPipelineStageFlags st = VK_PIPELINE_STAGE_TRANSFER_BIT;
      VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &s1[f][u], .pWaitDstStageMask = &st, .commandBufferCount = 1, .pCommandBuffers = &cm, .signalSemaphoreCount = 1, .pSignalSemaphores = &s1[f][u + 1]};
      CHECK(vkQueueSubmit(qu, 1, &su, u == subs - 1 ? fe[f] : VK_NULL_HANDLE)); if (pause) usleep(1000 * pause / subs);
    }
    CHECK(rel(qu, 1, &s1[f][subs], im[i], &fd[i]));
    double t = ms(); if (t - last > worst) worst = t - last; slow += t - last > 50; last = t;
  }
  printf("%d frames: average %.2f ms, slowest %.1f ms, over 50 ms: %d\n", frames, (ms() - start) / frames, worst, slow); _exit(0);
}
