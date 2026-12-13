// Imports an Android screen buffer into a Vulkan driver the way the system's swapchain does.
// Reproduces swapchain failures without an app: creates the image, then acquires it, clears it and hands it back
// 8 times, reports how long the fence took, and checks every pixel of a CPU readable copy of the test. These are the calls behind vkAcquireNextImageKHR and vkQueuePresentKHR. usage: anbtest <driver .so>
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <poll.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
typedef struct { int version, numFds, numInts, data[]; } handle_t;
typedef struct { VkStructureType sType; const void *pNext; const handle_t *handle; int stride, format, usage; struct { uint64_t consumer, producer; } usage2; uint64_t usage3; AHardwareBuffer *ahb; } NativeBuffer;
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int c, char **v) {
  setvbuf(stdout, 0, _IONBF, 0); // keep the output if the driver crashes
  void *h = dlopen(v[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  const handle_t *(*get)(AHardwareBuffer *) = (void *)dlsym(dlopen("libnativewindow.so", RTLD_NOW), "AHardwareBuffer_getNativeHandle");
  if (!gi || !get) { puts("missing symbols"); return 1; }
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in;
  if (((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in)) { puts("no instance"); return 1; }
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  float q = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &q};
  const char *ext[] = {"VK_ANDROID_native_buffer"};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 1, .ppEnabledExtensionNames = ext};
  VkDevice d; int r = ((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d); if (r) { printf("device %d\n", r); return 1; }
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  VkResult (*use)(VkDevice, VkFormat, VkImageUsageFlags, VkFlags, uint64_t *, uint64_t *) = (void *)gd(d, "vkGetSwapchainGrallocUsage2ANDROID");
  VkImageUsageFlags iu = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  int bad = 0; struct { int a; VkFormat f; const char *n; } f[] = {{AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, "RGBA8"}, {AHARDWAREBUFFER_FORMAT_R10G10B10A2_UNORM, VK_FORMAT_A2B10G10R10_UNORM_PACK32, "RGB10A2"}, {AHARDWAREBUFFER_FORMAT_R16G16B16A16_FLOAT, VK_FORMAT_R16G16B16A16_SFLOAT, "RGBA16F"}};
  for (int q2 = 0; q2 < 4; q2++) {
    int i = q2 % 3, cpu = q2 == 3; // the last round is RGBA8 again, readable by the CPU
    uint64_t con = 0, pro = 0; if (use) use(d, f[i].f, iu, 0, &con, &pro);
    AHardwareBuffer_Desc ds = {1380, 628, 1, f[i].a, con | pro | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY | (cpu ? AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN : 0)};
    AHardwareBuffer *b; r = AHardwareBuffer_allocate(&ds, &b); if (r) { printf("%s allocate %d (usage 0x%llx)\n", f[i].n, r, (long long)ds.usage); bad++; continue; }
    AHardwareBuffer_describe(b, &ds); const handle_t *hd = get(b);
    NativeBuffer nb = {1000010000, 0, hd, ds.stride, ds.format, (int)ds.usage, {con, pro}, ds.usage, b};
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &nb, .imageType = VK_IMAGE_TYPE_2D, .format = f[i].f, .extent = {1380, 628, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = iu};
    VkImage im; r = ((PFN_vkCreateImage)gd(d, "vkCreateImage"))(d, &ci, 0, &im); bad += r != 0;
    printf("%-8s vkCreateImage=%d  stride %u, %d fds, %d ints, usage 0x%llx\n", f[i].n, r, ds.stride, hd->numFds, hd->numInts, (long long)ds.usage);
    if (r) continue;
    VkResult (*acq)(VkDevice, VkImage, int, VkSemaphore, VkFence) = (void *)gd(d, "vkAcquireImageANDROID");
    VkResult (*rel)(VkQueue, uint32_t, const VkSemaphore *, VkImage, int *) = (void *)gd(d, "vkQueueSignalReleaseImageANDROID");
    if (!acq || !rel) { puts("  no acquire or release function"); bad++; continue; }
#define D(n) PFN_##n n = (PFN_##n)gd(d, #n)
    D(vkGetDeviceQueue); D(vkCreateCommandPool); D(vkAllocateCommandBuffers); D(vkBeginCommandBuffer); D(vkEndCommandBuffer); D(vkCmdPipelineBarrier); D(vkCmdClearColorImage); D(vkQueueSubmit); D(vkCreateSemaphore); D(vkCreateFence); D(vkWaitForFences); D(vkResetFences); D(vkDeviceWaitIdle);
    VkQueue qu; vkGetDeviceQueue(d, 0, 0, &qu);
    VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; VkCommandPool cp; vkCreateCommandPool(d, &pi, 0, &cp);
    VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; vkAllocateCommandBuffers(d, &cai, &cb);
    VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore s1, s2; vkCreateSemaphore(d, &si, 0, &s1); vkCreateSemaphore(d, &si, 0, &s2);
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fe; vkCreateFence(d, &fi, 0, &fe);
    int fd = -1; double worst = 0; long wrong = 0;
    for (int k = 0; k < 8; k++) {
      int a = acq(d, im, fd, s1, VK_NULL_HANDLE); // the driver takes the fence of the previous round
      VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cb, &bi);
      VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      VkImageMemoryBarrier mb = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, .image = im, .subresourceRange = rg};
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &mb);
      VkClearColorValue col = {{k / 8.f, 0, 1, 1}}; vkCmdClearColorImage(cb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &rg); vkEndCommandBuffer(cb);
      VkPipelineStageFlags st = VK_PIPELINE_STAGE_TRANSFER_BIT;
      VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &s1, .pWaitDstStageMask = &st, .commandBufferCount = 1, .pCommandBuffers = &cb, .signalSemaphoreCount = 1, .pSignalSemaphores = &s2};
      int b2 = a ? -99 : vkQueueSubmit(qu, 1, &su, fe), w = b2; fd = -1; // hand back at once, like a game, while the GPU still works
      double t0 = ms(); int c2 = w ? -99 : rel(qu, 1, &s2, im, &fd);       struct pollfd pf = {fd, POLLIN}; int po = fd >= 0 ? poll(&pf, 1, 3000) : 1; t0 = ms() - t0; if (t0 > worst) worst = t0;
      if (!b2) { w = vkWaitForFences(d, 1, &fe, 1, 3000000000ull); vkResetFences(d, 1, &fe); }
      if (cpu && po == 1) {
        unsigned char *px; AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, 0, (void **)&px);
        int red = (int)(k / 8.f * 255 + .5f);
        for (int y = 0; y < 628; y++) for (int x = 0; x < 1380; x++) { unsigned char *q3 = px + (y * ds.stride + x) * 4; int e = q3[0] - red; if (e < -1 || e > 1 || q3[2] != 255 || q3[3] != 255) wrong++; }
        AHardwareBuffer_unlock(b, 0);
      }
      if (a || b2 || w || c2 || po != 1) { printf("  round %d: acquire=%d submit=%d wait=%d release=%d fence=%s\n", k, a, b2, w, c2, po == 1 ? "ok" : "not signalled"); bad++; break; }
      if (k == 7) { printf("  8 rounds ok, slowest hand-back %.1f ms%s", worst, cpu ? "" : "\n"); if (cpu) printf(", wrong pixels %ld of %d\n", wrong, 8 * 1380 * 628); bad += wrong != 0; }
    }
    if (fd >= 0) close(fd); vkDeviceWaitIdle(d);
  }
  printf(bad ? "FAIL\n" : "OK\n"); return bad;
}
