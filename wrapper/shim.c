// Wrapper around libvulkan_panfrost.so that can hide device features, for A/B tests.
// Loads libvulkan_g1real.so from its own folder and forwards everything to it.
//
// Property debug.g1.mask is a comma separated list (default: hide nothing):
//   bc    textureCompressionBC
//   clip  shaderClipDistance, shaderCullDistance
//   zb    depthBounds
//   vs    vertexPipelineStoresAndAtomics
//   rb    robustBufferAccess, robustBufferAccess2, robustImageAccess2
//   stock every core feature the stock Arm r54p1 driver does not have (rb is not included)
//
// Property debug.g1.env sets driver switches before the driver loads, for apps that cannot
// set environment variables. Space separated, for example: PANVK_DEBUG=hsr_prepass
#include <android/dlext.h>
#include <android/log.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "g1mask", __VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))

// Layout from AOSP hardware/hardware.h and hardware/hwvulkan.h (LP64).
struct hw_module;
struct hw_device { uint32_t tag, version; struct hw_module *module; uint64_t reserved[12]; int (*close)(struct hw_device *); };
struct hw_methods { int (*open)(const struct hw_module *, const char *, struct hw_device **); };
struct hw_module { uint32_t tag; uint16_t module_api, hal_api; const char *id, *name, *author; struct hw_methods *methods; void *dso; uint64_t reserved[25]; };
struct vk_device { struct hw_device common; void *enumerate_ext; void *create_instance; PFN_vkGetInstanceProcAddr gipa; };
_Static_assert(sizeof(struct hw_module) == 248, "hw_module_t layout");
_Static_assert(sizeof(struct hw_device) == 120, "hw_device_t layout");

enum { BC = 1, CLIP = 2, ZB = 4, VS = 8, RB = 16, REST = 32 };
static unsigned mask;
static void *real;
static PFN_vkGetInstanceProcAddr real_gipa;
static PFN_vkGetPhysicalDeviceFeatures real_f1;
static PFN_vkGetPhysicalDeviceFeatures2 real_f2;

static void read_mask(void) {
  char v[PROP_VALUE_MAX] = "", *save, *t;
  __system_property_get("debug.g1.mask", v);
  LOG("debug.g1.mask='%s'", v);
  mask = 0;
  for (t = strtok_r(v, ",", &save); t; t = strtok_r(0, ",", &save)) {
    if (!strcmp(t, "bc")) mask |= BC;
    else if (!strcmp(t, "clip")) mask |= CLIP;
    else if (!strcmp(t, "zb")) mask |= ZB;
    else if (!strcmp(t, "vs")) mask |= VS;
    else if (!strcmp(t, "rb")) mask |= RB;
    else if (!strcmp(t, "stock")) mask |= BC | CLIP | ZB | VS | REST;
    else LOG("unknown mask '%s' ignored", t);
  }
}

static void set_env(void) {
  char v[PROP_VALUE_MAX] = "", *save, *t, *eq;
  __system_property_get("debug.g1.env", v);
  LOG("debug.g1.env='%s'", v);
  for (t = strtok_r(v, " ", &save); t; t = strtok_r(0, " ", &save)) {
    eq = strchr(t, '=');
    // Only driver switches, so a stray property cannot change anything else in the app.
    if (!eq || (strncmp(t, "PANVK_", 6) && strncmp(t, "PAN_", 4) && strncmp(t, "MESA_", 5) && strncmp(t, "BIFROST_", 8))) { LOG("'%s' ignored", t); continue; }
    *eq = 0;
    setenv(t, eq + 1, 1);
  }
}

static void hide(VkPhysicalDeviceFeatures *f) {
  if (mask & BC) f->textureCompressionBC = 0;
  if (mask & CLIP) f->shaderClipDistance = f->shaderCullDistance = 0;
  if (mask & ZB) f->depthBounds = 0;
  if (mask & VS) f->vertexPipelineStoresAndAtomics = 0;
  if (mask & RB) f->robustBufferAccess = 0;
  if (mask & REST) f->pipelineStatisticsQuery = f->shaderTessellationAndGeometryPointSize = f->fillModeNonSolid = 0;
}

static VKAPI_ATTR void VKAPI_CALL features1(VkPhysicalDevice p, VkPhysicalDeviceFeatures *f) { real_f1(p, f); hide(f); }
static VKAPI_ATTR void VKAPI_CALL features2(VkPhysicalDevice p, VkPhysicalDeviceFeatures2 *f) {
  real_f2(p, f);
  hide(&f->features);
  if (mask & RB)
    for (VkBaseOutStructure *s = f->pNext; s; s = s->pNext)
      if (s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT) {
        VkPhysicalDeviceRobustness2FeaturesEXT *r = (void *)s;
        r->robustBufferAccess2 = r->robustImageAccess2 = 0;
      }
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gipa(VkInstance i, const char *n) {
  PFN_vkVoidFunction f = real_gipa(i, n);
  if (!f || !mask) return f;
  if (!strcmp(n, "vkGetPhysicalDeviceFeatures")) { real_f1 = (void *)f; return (PFN_vkVoidFunction)features1; }
  if (!strcmp(n, "vkGetPhysicalDeviceFeatures2") || !strcmp(n, "vkGetPhysicalDeviceFeatures2KHR")) { real_f2 = (void *)f; return (PFN_vkVoidFunction)features2; }
  return f;
}

static int load(void) {
  if (real) return 1;
  set_env();
  Dl_info me; char path[1024] = "";
  if (dladdr((void *)load, &me) && me.dli_fname) {
    const char *s = strrchr(me.dli_fname, '/');
    size_t n = s ? (size_t)(s + 1 - me.dli_fname) : 0;
    if (n + sizeof "libvulkan_g1real.so" <= sizeof path) { memcpy(path, me.dli_fname, n); strcpy(path + n, "libvulkan_g1real.so"); }
  }
  if (path[0]) real = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!real) real = dlopen("libvulkan_g1real.so", RTLD_NOW | RTLD_LOCAL);
  if (!real) { LOG("cannot load the real driver: %s", dlerror()); return 0; }
  read_mask();
  return 1;
}

static int open_device(const struct hw_module *m, const char *id, struct hw_device **out) {
  if (!load()) return -1;
  struct hw_module *rm = dlsym(real, "HMI");
  if (!rm) { LOG("the real driver has no HMI"); return -1; }
  int r = rm->methods->open(rm, id, out);
  if (r) return r;
  struct vk_device *d = (void *)*out;
  if (d->gipa != gipa) { real_gipa = d->gipa; d->gipa = gipa; }
  return 0;
}

static struct hw_methods methods = {open_device};
// 'HWMT', HWVULKAN_MODULE_API_VERSION_0_1, HARDWARE_HAL_API_VERSION 1.0
EXPORT struct hw_module HMI = {.tag = 0x48574d54, .module_api = 1, .hal_api = 0x100, .id = "vulkan", .name = "PanVK G1 feature mask", .author = "DanishSalute", .methods = &methods};

EXPORT PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance i, const char *n) {
  if (!load()) return 0;
  if (!real_gipa) real_gipa = (void *)dlsym(real, "vk_icdGetInstanceProcAddr");
  return real_gipa ? gipa(i, n) : 0;
}
