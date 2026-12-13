// Imports an Android screen buffer into a Vulkan driver the way the system's swapchain does.
// Reproduces vkCreateSwapchainKHR failures without an app. usage: anbtest <driver .so>
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <stdio.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
typedef struct { int version, numFds, numInts, data[]; } handle_t;
typedef struct { VkStructureType sType; const void *pNext; const handle_t *handle; int stride, format, usage; struct { uint64_t consumer, producer; } usage2; uint64_t usage3; AHardwareBuffer *ahb; } NativeBuffer;
int main(int c, char **v) {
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
  for (int i = 0; i < 3; i++) {
    uint64_t con = 0, pro = 0; if (use) use(d, f[i].f, iu, 0, &con, &pro);
    AHardwareBuffer_Desc ds = {1380, 628, 1, f[i].a, con | pro | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY};
    AHardwareBuffer *b; r = AHardwareBuffer_allocate(&ds, &b); if (r) { printf("%s allocate %d (usage 0x%llx)\n", f[i].n, r, (long long)ds.usage); bad++; continue; }
    AHardwareBuffer_describe(b, &ds); const handle_t *hd = get(b);
    NativeBuffer nb = {1000010000, 0, hd, ds.stride, ds.format, (int)ds.usage, {con, pro}, ds.usage, b};
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &nb, .imageType = VK_IMAGE_TYPE_2D, .format = f[i].f, .extent = {1380, 628, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = iu};
    VkImage im; r = ((PFN_vkCreateImage)gd(d, "vkCreateImage"))(d, &ci, 0, &im); bad += r != 0;
    printf("%-8s vkCreateImage=%d  stride %u, %d fds, %d ints, usage 0x%llx\n", f[i].n, r, ds.stride, hd->numFds, hd->numInts, (long long)ds.usage);
  }
  printf(bad ? "FAIL\n" : "OK\n"); return bad;
}
