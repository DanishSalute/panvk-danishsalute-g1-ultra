// Checks VK_KHR_present_wait on a real Android swapchain without an app: the window comes from an AImageReader, so nothing
// shows on the screen. Presents 6 frames with present ids 1 to 6 and waits for each, once with a 1 s timeout and once with
// UINT64_MAX. A crash here is the crash vktest reports in wsi.present_wait. Runs for under a second.
// usage: presentwaittest <driver .so>      Prints OK at the end when every wait returned VK_SUCCESS.
// PANVK_ANDROID_PRESENT_THREAD=1 in the environment tests the swapchain's present thread as well.
#include <android/native_window.h>
#include <dlfcn.h>
#include <media/NdkImageReader.h>
#include <stdio.h>
#include <stdint.h>
#define VK_USE_PLATFORM_ANDROID_KHR
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#define CHECK(x) do { VkResult r_ = (x); if (r_) { printf("%s = %d\n", #x, r_); return 1; } } while (0)
int main(int c, char **v) {
  setvbuf(stdout, 0, _IONBF, 0); if (c < 2) { puts("usage: presentwaittest <driver .so>"); return 1; }
  void *h = dlopen(v[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  AImageReader *rd; ANativeWindow *win;
  if (AImageReader_newWithUsage(64, 64, AIMAGE_FORMAT_RGBA_8888, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, 8, &rd) || AImageReader_getWindow(rd, &win)) { puts("no AImageReader window"); return 1; }
  const char *iext[] = {"VK_KHR_surface", "VK_KHR_android_surface"};
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai, .enabledExtensionCount = 2, .ppEnabledExtensionNames = iext}; VkInstance in;
  CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkAndroidSurfaceCreateInfoKHR sci = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, .window = win}; VkSurfaceKHR sf;
  CHECK(((PFN_vkCreateAndroidSurfaceKHR)gi(in, "vkCreateAndroidSurfaceKHR"))(in, &sci, 0, &sf));
  VkPhysicalDevicePresentWaitFeaturesKHR pw = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
  VkPhysicalDevicePresentIdFeaturesKHR pid = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR, &pw};
  VkPhysicalDeviceFeatures2 f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &pid};
  ((PFN_vkGetPhysicalDeviceFeatures2)gi(in, "vkGetPhysicalDeviceFeatures2"))(p, &f2);
  printf("presentId %u presentWait %u\n", pid.presentId, pw.presentWait); if (!pid.presentId || !pw.presentWait) { puts("not offered"); return 0; }
  float q = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &q};
  const char *ext[] = {"VK_KHR_swapchain", "VK_KHR_present_id", "VK_KHR_present_wait"};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f2, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 3, .ppEnabledExtensionNames = ext}; VkDevice d;
  CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
#define D(n) PFN_##n n = (PFN_##n)gd(d, #n)
  D(vkCreateSwapchainKHR); D(vkGetSwapchainImagesKHR); D(vkAcquireNextImageKHR); D(vkQueuePresentKHR); D(vkWaitForPresentKHR); D(vkDestroySwapchainKHR);
  D(vkGetDeviceQueue); D(vkCreateFence); D(vkWaitForFences); D(vkResetFences); D(vkDeviceWaitIdle); D(vkDestroyDevice);
  if (!vkWaitForPresentKHR) { puts("vkWaitForPresentKHR is NULL"); return 1; }
  VkSwapchainCreateInfoKHR sw = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = sf, .minImageCount = 3, .imageFormat = VK_FORMAT_R8G8B8A8_UNORM,
    .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, .imageExtent = {64, 64}, .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
    .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, .compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = 1};
  VkSwapchainKHR sc; CHECK(vkCreateSwapchainKHR(d, &sw, 0, &sc)); puts("swapchain made");
  VkQueue qu; vkGetDeviceQueue(d, 0, 0, &qu); VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fe; vkCreateFence(d, &fi, 0, &fe);
  int bad = 0;
  for (uint64_t id = 1; id <= 6; id++) {
    uint32_t idx; CHECK(vkAcquireNextImageKHR(d, sc, 1000000000ull, VK_NULL_HANDLE, fe, &idx));
    CHECK(vkWaitForFences(d, 1, &fe, 1, 1000000000ull)); vkResetFences(d, 1, &fe);
    VkPresentIdKHR pi = {VK_STRUCTURE_TYPE_PRESENT_ID_KHR, .swapchainCount = 1, .pPresentIds = &id};
    VkPresentInfoKHR pr = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, &pi, .swapchainCount = 1, .pSwapchains = &sc, .pImageIndices = &idx};
    CHECK(vkQueuePresentKHR(qu, &pr));
    uint64_t to = id % 2 ? 1000000000ull : UINT64_MAX;
    printf("frame %llu: waiting, timeout %s\n", (unsigned long long)id, id % 2 ? "1 s" : "UINT64_MAX");
    VkResult r = vkWaitForPresentKHR(d, sc, id, to); printf("frame %llu: vkWaitForPresentKHR = %d\n", (unsigned long long)id, r); bad += r != VK_SUCCESS;
    AImage *im; while (AImageReader_acquireNextImage(rd, &im) == AMEDIA_OK) AImage_delete(im);
  }
  VkResult r = vkWaitForPresentKHR(d, sc, 1, 0); printf("old id, timeout 0: %d\n", r); bad += r != VK_SUCCESS;
  vkDeviceWaitIdle(d); vkDestroySwapchainKHR(d, sc, 0); vkDestroyDevice(d, 0);
  puts(bad ? "FAIL" : "OK"); return bad != 0;
}
