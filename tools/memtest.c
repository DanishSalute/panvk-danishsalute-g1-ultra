// Prints how much memory a driver asks for per image, for formats and sizes games use. Compare with the phone's own driver.
// usage: memtest <driver .so | libvulkan.so>      "plain" is the size of the pixels alone, including mipmaps.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
static const struct { const char *name; VkFormat f; int blk, bytes; } fm[] = {{"BC1", VK_FORMAT_BC1_RGBA_UNORM_BLOCK, 4, 8}, {"BC3", VK_FORMAT_BC3_UNORM_BLOCK, 4, 16}, {"BC5", VK_FORMAT_BC5_UNORM_BLOCK, 4, 16}, {"BC7", VK_FORMAT_BC7_UNORM_BLOCK, 4, 16}, {"ASTC 4x4", VK_FORMAT_ASTC_4x4_UNORM_BLOCK, 4, 16}, {"ASTC 6x6", VK_FORMAT_ASTC_6x6_UNORM_BLOCK, 6, 16}, {"ASTC 8x8", VK_FORMAT_ASTC_8x8_UNORM_BLOCK, 8, 16}, {"ETC2 RGB", VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, 4, 8}, {"RGBA8", VK_FORMAT_R8G8B8A8_UNORM, 1, 4}, {"R11G11B10F", VK_FORMAT_B10G11R11_UFLOAT_PACK32, 1, 4}, {"RGBA16F", VK_FORMAT_R16G16B16A16_SFLOAT, 1, 8}, {"D32", VK_FORMAT_D32_SFLOAT, 1, 4}, {"D32S8", VK_FORMAT_D32_SFLOAT_S8_UINT, 1, 5}, {"D24S8", VK_FORMAT_D24_UNORM_S8_UINT, 1, 4}, {"D16", VK_FORMAT_D16_UNORM, 1, 2}};
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; } PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; if (((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in)) return 1; uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; if (((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)) return 1;
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr"); PFN_vkCreateImage ci = (void *)gd(d, "vkCreateImage"); PFN_vkDestroyImage de = (void *)gd(d, "vkDestroyImage"); PFN_vkGetImageMemoryRequirements mr = (void *)gd(d, "vkGetImageMemoryRequirements"); PFN_vkGetPhysicalDeviceImageFormatProperties fp = (void *)gi(in, "vkGetPhysicalDeviceImageFormatProperties");
  for (int use = 0; use < 2; use++) for (int f = 0; f < (int)(sizeof fm / sizeof *fm); f++) { int tex = use == 0; if (!tex && f < 8) continue; if (tex && f > 8) continue;
    static const int sz[3] = {256, 1024, 2048}; for (int s = 0; s < (tex ? 3 : 1); s++) { int w = tex ? sz[s] : 1280, hh = tex ? sz[s] : 720, mips = 1; if (tex) while (w >> mips) mips++;
      int depth = fm[f].f >= VK_FORMAT_D16_UNORM && fm[f].f <= VK_FORMAT_D32_SFLOAT_S8_UINT; VkImageUsageFlags u = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (tex ? 0 : depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
      VkImageFormatProperties q; if (fp(p, fm[f].f, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, u, 0, &q)) { printf("%-11s %-7s %4dx%-4d not supported\n", fm[f].name, tex ? "texture" : "target", w, hh); break; }
      VkImageCreateInfo i = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[f].f, .extent = {w, hh, 1}, .mipLevels = mips, .arrayLayers = 1, .samples = 1, .usage = u}; VkImage im; if (ci(d, &i, 0, &im)) { puts("create failed"); continue; } VkMemoryRequirements r; mr(d, im, &r);
      double plain = 0; for (int l = 0; l < mips; l++) { int x = w >> l, y = hh >> l, k = fm[f].blk; if (!x) x = 1; if (!y) y = 1; plain += (double)((x + k - 1) / k) * ((y + k - 1) / k) * fm[f].bytes; }
      printf("%-11s %-7s %4dx%-4d %9.0f KiB  x%.2f\n", fm[f].name, tex ? "texture" : "target", w, hh, r.size / 1024.0, r.size / plain); de(d, im, 0); } }
  _exit(0);
}
