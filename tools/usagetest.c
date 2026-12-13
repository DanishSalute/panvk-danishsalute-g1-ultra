// Asks the driver which memory usage a screen image needs, the way Android does it inside an app, and allocates such an image.
// usage: usagetest <driver .so>      Passes if the image is uncompressed: a compressed one needs extra memory for its header.
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
typedef struct { int version, numFds, numInts, data[]; } handle_t; const handle_t *AHardwareBuffer_getNativeHandle(const AHardwareBuffer *);
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; if (((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in)) { puts("no instance\nFAIL"); return 1; }
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceExternalImageFormatInfo ei = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO, 0, VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
  VkPhysicalDeviceImageFormatInfo2 ii = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2, &ei, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
  VkAndroidHardwareBufferUsageANDROID u = {VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_USAGE_ANDROID}; VkImageFormatProperties2 ip = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, &u};
  int r = ((PFN_vkGetPhysicalDeviceImageFormatProperties2)gi(in, "vkGetPhysicalDeviceImageFormatProperties2"))(p, &ii, &ip); printf("query %d, usage 0x%llx\n", r, (unsigned long long)u.androidHardwareBufferUsage);
  // Android adds the use by the display and as a texture itself.
  AHardwareBuffer_Desc ds = {1236, 778, 1, AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM, u.androidHardwareBufferUsage | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE}; AHardwareBuffer *b; int e = AHardwareBuffer_allocate(&ds, &b);
  if (r || e) { printf("allocate %d\nFAIL\n", e); _exit(1); }
  AHardwareBuffer_describe(b, &ds); const handle_t *nh = AHardwareBuffer_getNativeHandle(b); long size = 0, plain = ((long)ds.stride * ds.height * 4 + 4095) & ~4095l;
  for (int i = 0; i < nh->numFds; i++) { long z = lseek(nh->data[i], 0, SEEK_END); if (z > size) size = z; }
  printf("image %ld bytes, uncompressed needs %ld\n%s\n", size, plain, size == plain ? "OK" : "FAIL"); _exit(size != plain);
}
