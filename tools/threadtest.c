// Measures compute jobs with different workgroup sizes and checks every result against the processor. Shows how well a driver fills the threads of a core.
// usage: threadtest <driver .so | libvulkan.so> [timed runs per job] [rounds in percent]     Same rounds for every driver, or the times mean nothing.
//        threadtest <driver .so | libvulkan.so> values     No times, only right or wrong: many small jobs that show it when threads of several workgroups run side by side and disturb each other.
//        threadtest limits     Prints the thread limits the kernel driver reports, and the task sizes that follow from them. Loads no driver, changes nothing.
// ONLY=text runs only the jobs with this text in their name.
// INDIRECT=1 reads the number of workgroups from a buffer. PanVK always sized these jobs with all threads of a core, so they show what is possible. "values" does it anyway.
// SPOIL=1 lets the shader write one wrong value in every checked run. The test must fail then.
// ROBUST=1 turns on robustBufferAccess, which adds size checks to the shaders.
// With our driver, PANVK_CS_MERGE=0 keeps the threads of different workgroups apart, as in v0.6.0.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include "shaders/threadtest.inc"
static const char *job = "setup";
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (%s)\nFAIL\n", #x, r_, job); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
#define KINDS(K) K(ARITHMETIC) K(REGISTERS) K(SCRATCH) K(SHARED) K(MEMORY) K(COPY) K(TEXTURE) K(IDS) K(RESOURCES) K(ATOMICS) K(LOCALS) K(ALONE)
#define NAME(k) k,
enum kind { KINDS(NAME) KIND_COUNT };
#define CODE(k) {code_##k, sizeof code_##k},
static const struct { const uint32_t *code; size_t size; } shaders[] = {KINDS(CODE)};
enum { THREADS = 1 << 20, MEMORY_THREADS = 1 << 18, WORDS = 64, MAX_RUNS = 1000, COPY_BYTES = THREADS * 64, GUARD = 64, OUT_WORDS = 4096, IMAGE = 64 };
struct push { uint32_t width, rounds, spoil, pad, base[3]; };
static const struct { const char *name; enum kind kind; uint32_t x, y, rounds; } jobs[] = {
  {"arithmetic, 1 thread per workgroup", ARITHMETIC, 1, 1, 400}, {"arithmetic, 2x2", ARITHMETIC, 2, 2, 400}, {"arithmetic, 4x1", ARITHMETIC, 4, 1, 400}, {"arithmetic, 5", ARITHMETIC, 5, 1, 400}, {"arithmetic, 8x1", ARITHMETIC, 8, 1, 400},
  {"arithmetic, 17", ARITHMETIC, 17, 1, 400}, {"arithmetic, 8x8", ARITHMETIC, 8, 8, 400}, {"arithmetic, 64", ARITHMETIC, 64, 1, 400}, {"arithmetic, 256", ARITHMETIC, 256, 1, 400}, {"arithmetic, 1024", ARITHMETIC, 1024, 1, 400},
  {"over 32 registers, 64", REGISTERS, 64, 1, 150}, {"over 32 registers, 256", REGISTERS, 256, 1, 150},
  {"scratch memory, 1", SCRATCH, 1, 1, 50}, {"scratch memory, 16", SCRATCH, 16, 1, 50}, {"scratch memory, 8x8", SCRATCH, 8, 8, 50}, {"scratch memory, 256", SCRATCH, 256, 1, 50},
  {"shared memory, 16", SHARED, 16, 1, 50}, {"shared memory, 8x8", SHARED, 8, 8, 50}, {"shared memory, 256", SHARED, 256, 1, 50},
  {"scratch and shared memory, 16", MEMORY, 16, 1, 50}, {"scratch and shared memory, 8x8", MEMORY, 8, 8, 50}, {"scratch and shared memory, 64", MEMORY, 64, 1, 50}, {"scratch and shared memory, 256", MEMORY, 256, 1, 50},
  {"copy of 64 MiB, 1", COPY, 1, 1, 1}, {"copy of 64 MiB, 64", COPY, 64, 1, 1}, {"texture, 1", TEXTURE, 1, 1, 32}, {"texture, 8x8", TEXTURE, 8, 8, 32}, {"texture, 64", TEXTURE, 64, 1, 32},
};
// The jobs of "values": every shader with every workgroup size and every number of workgroups, as a normal, an indirect and a shifted dispatch.
static const struct { const char *name; enum kind kind; } checks[] = {{"numbers of the workgroup and the thread", IDS}, {"buffers, textures and images per workgroup", RESOURCES}, {"shared counters", ATOMICS}, {"scratch memory and uneven loops", LOCALS}, {"shared memory without a barrier", ALONE}};
static const uint32_t sizes[][3] = {{1, 1, 1}, {2, 1, 1}, {4, 1, 1}, {2, 2, 1}, {5, 1, 1}, {8, 1, 1}, {3, 3, 1}, {2, 2, 3}, {17, 1, 1}, {8, 8, 1}}, counts[][3] = {{1, 1, 1}, {7, 1, 1}, {13, 5, 3}, {64, 33, 2}}, base[3] = {3, 2, 1};
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
static int by_time(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

// The numbers come from the kernel's list of GPU properties: a 32-bit header with the key and the size of the value, then the value.
static uint64_t prop(const uint8_t *b, int size, uint32_t key) {
  for (int o = 0; o + 4 <= size;) { uint32_t h; memcpy(&h, b + o, 4); o += 4; int n = 1 << (h & 3); if (o + n > size) break; if (h >> 2 == key) { uint64_t v = 0; memcpy(&v, b + o, n); return v; } o += n; }
  return 0;
}
static int limits(void) {
  struct { uint16_t major, minor; } version = {0}; uint32_t flags = 0; struct { uint64_t buffer; uint32_t size, flags; } get = {0};
  int f = open("/dev/mali0", O_RDWR | O_CLOEXEC); if (f < 0) { perror("/dev/mali0"); return 1; }
  // The kernel answers only after the version is agreed on and the context has its flags.
  if (ioctl(f, _IOWR(0x80, 52, version), &version) && ioctl(f, _IOWR(0x80, 0, version), &version)) { perror("version"); return 1; }
  if (ioctl(f, _IOW(0x80, 1, flags), &flags)) { perror("context flags"); return 1; }
  int size = ioctl(f, _IOW(0x80, 3, get), &get); if (size <= 0) { perror("size of the properties"); return 1; }
  uint8_t *b = malloc(size); get.buffer = (uintptr_t)b; get.size = size; if (ioctl(f, _IOW(0x80, 3, get), &get) < 0) { perror("properties"); return 1; }
  uint32_t threads = prop(b, size, 56), group = prop(b, size, 57), features = prop(b, size, 59), scratch = prop(b, size, 84), tasks = features >> 24;
  uint32_t low = features & 0xffff, regs = features & 0x3fffff; if (!tasks) tasks = 1;
  printf("kernel interface %d.%d, GPU id %#x, cores %#llx\n", version.major, version.minor, (unsigned)prop(b, size, 55), (unsigned long long)prop(b, size, 25));
  printf("threads per core %u, threads per workgroup %u, threads per barrier %u, tasks per core %u\n", threads, group, (unsigned)prop(b, size, 58), tasks);
  printf("thread features %#x: registers per core %u (22 bits), %u (16 bits, what PanVK reads here, 0 means 32 for every thread)\n", features, regs, low);
  printf("threads that need scratch memory per core: %u\n", scratch);
  if (!threads || !group) { puts("FAIL"); return 1; }
  if (!low) low = threads * 32;
  // calculate_task_axis_and_increment() of PanVK, for jobs with many workgroups
  for (int big = 0; big < 2; big++) {
    uint32_t all = low / (big ? 64 : 32); if (all > threads) all = threads; uint32_t one = all < group ? all : group;
    printf("%s 32 registers: %u threads per core, limited to one workgroup %u. Workgroups per task, limited and not:", big ? "over" : "up to", all, one);
    for (uint32_t s = 1; s <= 1024; s *= 4) { uint32_t o = (one + tasks - 1) / tasks / s, n = (all + tasks - 1) / tasks / s; printf(" %u: %u %u%s", s, o ? o : 1, n ? n : 1, s < 1024 ? "," : "\n"); }
  }
  puts("OK"); return 0;
}

static float wrap(float x) { return x - floorf(x * (1.0f / 4096)) * 4096; }
static uint32_t mixed(uint32_t h, uint32_t v) { h = (h ^ v) * 16777619u; return h ^ h >> 15; }
static uint32_t source(uint32_t i) { return i * 2654435761u ^ i >> 7; } // what is in the buffer to copy
static uint32_t texel(uint32_t pic, uint32_t x, uint32_t y) { return mixed(mixed(pic + 11, x), y); } // and in the pictures
static uint32_t word_in(uint32_t buffer, uint32_t i) { return mixed(buffer + 101, i); }
static void expect(enum kind kind, uint32_t size, uint32_t rounds, uint32_t threads, uint32_t *out) {
  if (kind == COPY) return;
  if (kind == SCRATCH) {
    for (uint32_t id = 0; id < threads; id++) {
      uint32_t own[64], h = 0; for (uint32_t i = 0; i < 64; i++) own[i] = id * 2654435761u + i * 40503u;
      for (uint32_t k = 0; k < rounds; k++) for (uint32_t i = 0; i < 4; i++) { uint32_t *w = &own[(id + k * 11 + i * 17) % 64]; *w = *w * 5 + own[(id + k * 7 + i * 13) % 64]; }
      for (uint32_t i = 0; i < 64; i++) h = h * 31 + own[i]; out[id] = h;
    }
    return;
  }
  if (kind == TEXTURE) {
    uint32_t *t = malloc(512 * 512 * 4); for (uint32_t i = 0; i < 512 * 512; i++) t[i] = texel(3, i & 511, i >> 9);
    for (uint32_t id = 0; id < threads; id++) { uint32_t h = mixed(1, id); for (uint32_t k = 0; k < rounds; k++) h = mixed(h, t[h & 0x3ffff]); out[id] = h; }
    free(t); return;
  }
  if (kind == ARITHMETIC || kind == REGISTERS) {
    int n = kind == REGISTERS ? 44 : 16; static uint32_t base[1024];
    for (int s = 0; s < 1024; s++) {
      float v[44]; for (int i = 0; i < n; i++) v[i] = wrap(s * 3.0f + i * 37.0f);
      for (uint32_t k = 0; k < rounds; k++) for (int i = 0; i < n; i++) v[i] = wrap(v[i] * 1021.0f + v[(i + 1) % n]);
      base[s] = 0; for (int i = 0; i < n; i++) base[s] = base[s] * 31 + (uint32_t)v[i];
    }
    for (uint32_t id = 0; id < threads; id++) out[id] = base[id & 1023] ^ id * 2654435761u;
    return;
  }
  // size holds the width of a workgroup in the upper half and its height in the lower one
  static uint32_t own[1024][WORDS], handed[1024][4], ids[1024];
  uint32_t lx = size >> 16, ly = size & 0xffff, n = lx * ly, side = ly > 1 ? 512 : MEMORY_THREADS;
  if (kind == SHARED) {
    static uint32_t v[1024][4], was[1024][4];
    for (uint32_t g = 0; g < threads / n; g++) {
      uint32_t gx = g % (side / lx), gy = g / (side / lx);
      for (uint32_t t = 0; t < n; t++) { ids[t] = (gy * ly + t / lx) * side + gx * lx + t % lx; for (uint32_t i = 0; i < 4; i++) v[t][i] = ids[t] * 2654435761u + i * 40503u; }
      for (uint32_t k = 0; k < rounds; k++) { memcpy(was, v, n * 16); for (uint32_t t = 0; t < n; t++) for (uint32_t i = 0; i < 4; i++) v[t][i] = v[t][i] * 5 + was[(t + k * 5 + 1) % n][(i + 1) % 4]; }
      for (uint32_t t = 0; t < n; t++) out[ids[t]] = ((v[t][0] * 31 + v[t][1]) * 31 + v[t][2]) * 31 + v[t][3];
    }
    return;
  }
  for (uint32_t g = 0; g < threads / n; g++) {
    uint32_t gx = g % (side / lx), gy = g / (side / lx);
    for (uint32_t t = 0; t < n; t++) { ids[t] = (gy * ly + t / lx) * side + gx * lx + t % lx; for (uint32_t i = 0; i < WORDS; i++) own[t][i] = ids[t] * 2654435761u + i * 40503u; }
    for (uint32_t k = 0; k < rounds; k++) {
      for (uint32_t t = 0; t < n; t++) for (uint32_t i = 0; i < 4; i++) handed[t][i] = own[t][(ids[t] + k * 7 + i * 13) % WORDS];
      for (uint32_t t = 0; t < n; t++) for (uint32_t i = 0; i < 4; i++) { uint32_t *w = &own[t][(ids[t] + k * 11 + i * 17) % WORDS]; *w = *w * 5 + handed[(t + k * 5 + 1) % n][i]; }
    }
    for (uint32_t t = 0; t < n; t++) { uint32_t r = 0; for (uint32_t i = 0; i < WORDS; i++) r = r * 31 + own[t][i]; out[ids[t]] = r; }
  }
}

// The same for the jobs of "values". outs and images hold what the shared buffers and images must have afterwards.
static void expect_values(enum kind kind, const uint32_t *l, const uint32_t *count, const uint32_t *b, uint32_t *out, uint32_t outs[4][OUT_WORDS], uint32_t images[4][IMAGE * IMAGE]) {
  const uint32_t n = l[0] * l[1] * l[2]; memset(outs, 0, 16 * OUT_WORDS);
  for (uint32_t i = 0; i < 4; i++) for (uint32_t k = 0; k < IMAGE * IMAGE; k++) images[i][k] = k < IMAGE * 32 ? texel(i + 50, k % IMAGE, k / IMAGE) : 0;
  for (uint32_t group = 0; group < count[0] * count[1] * count[2]; group++) for (uint32_t me = 0; me < n; me++) {
    const uint32_t wg[3] = {b[0] + group % count[0], b[1] + group / count[0] % count[1], b[2] + group / count[0] / count[1]}, lo[3] = {me % l[0], me / l[0] % l[1], me / l[0] / l[1]}, at = group * n + me, h = mixed(7, at); uint32_t v = h;
    if (kind == IDS) {
      for (int i = 0; i < 3; i++) v = mixed(v, wg[i]); for (int i = 0; i < 3; i++) v = mixed(v, lo[i]);
      for (int i = 0; i < 3; i++) v = mixed(v, wg[i] * l[i] + lo[i]); for (int i = 0; i < 3; i++) v = mixed(v, count[i]);
    } else if (kind == RESOURCES) {
      uint32_t i = (wg[0] + wg[1] * 3 + wg[2]) % 4, j = (wg[0] / 2 + wg[1]) % 4, s = (wg[0] + wg[2]) % 2, len = (i + 1) * 256, k = len / 256 % 4, size = 64u << j, x = h >> 3 & 63, y = h >> 12 & 63;
      v = mixed(mixed(v, len), word_in(i, h % len)); v = mixed(v, word_in(j + 4, h % 64 * 4 + (h >> 8 & 3))); v = mixed(v, word_in(k + 4, (h >> 10 & 63) * 4 + 1));
      v = mixed(mixed(v, size), texel(i, h & 63, h >> 6 & 63)); v = mixed(v, s ? texel(j, size - 1, size - 1) : texel(j, x, y)); v = mixed(v, texel(i + 50, h & 63, h >> 7 & 31));
      uint32_t word = h >> 5 & 1023; x = h >> 4 & 63; y = h >> 13 & 15; outs[j][word] += h; outs[i][1024 + word] = word * 4 + i + 1; images[i][(32 + y) * IMAGE + x] += h; images[j][(48 + y) * IMAGE + x] = y * 256 + x * 4 + j + 1;
    } else if (kind == ATOMICS) {
      uint32_t word = h >> 5 & 1023; v = at; outs[0][0]++; if (outs[1][word] < h) outs[1][word] = h; outs[1][1024 + word] ^= h; outs[2][wg[0] % 64]++;
    } else if (kind == LOCALS) {
      uint32_t own[32]; for (uint32_t i = 0; i < 32; i++) own[i] = h + i * 40503u;
      if (group % 11 != 3) for (uint32_t k = 0; k < 3 + group % 7 + me % 3; k++) { own[(v + k) % 32] = own[(v >> 5) % 32] * 5 + k; if (group % 5 == 1 && k > 2) continue; v = mixed(v, own[(h + k) % 32]); if (v % 13 == 0) break; }
    } else { uint32_t own = h; for (uint32_t k = 0; k < 8; k++) { v = mixed(v, own); own += k + 1; } }
    out[at] = v;
  }
}

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); if (c < 2) { puts("usage: threadtest <driver .so | libvulkan.so | limits> [timed runs per job | values] [rounds in percent]"); return 1; }
  if (!strcmp(a[1], "limits")) return limits();
  int only_values = c > 2 && !strcmp(a[2], "values"), runs = c > 2 && !only_values ? atoi(a[2]) : 20, percent = c > 3 ? atoi(a[3]) : 100, indirect = getenv("INDIRECT") != 0, spoil = getenv("SPOIL") != 0; const char *only = getenv("ONLY");
  if (runs < 1) runs = 1; if (runs > MAX_RUNS) runs = MAX_RUNS;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceProperties pp; ((PFN_vkGetPhysicalDeviceProperties)gi(in, "vkGetPhysicalDeviceProperties"))(p, &pp); const VkPhysicalDeviceLimits *l = &pp.limits;
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  VkPhysicalDeviceFeatures can, use = {0}; ((PFN_vkGetPhysicalDeviceFeatures)gi(in, "vkGetPhysicalDeviceFeatures"))(p, &can); use.robustBufferAccess = getenv("ROBUST") && can.robustBufferAccess;
  use.shaderUniformBufferArrayDynamicIndexing = can.shaderUniformBufferArrayDynamicIndexing; use.shaderSampledImageArrayDynamicIndexing = can.shaderSampledImageArrayDynamicIndexing;
  use.shaderStorageBufferArrayDynamicIndexing = can.shaderStorageBufferArrayDynamicIndexing; use.shaderStorageImageArrayDynamicIndexing = can.shaderStorageImageArrayDynamicIndexing;
  int choose = use.shaderUniformBufferArrayDynamicIndexing && use.shaderSampledImageArrayDynamicIndexing && use.shaderStorageBufferArrayDynamicIndexing && use.shaderStorageImageArrayDynamicIndexing;
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &use};
  VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkAllocateMemory); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreatePipelineLayout); F(vkCreateComputePipelines);
  F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets); F(vkCreateCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdBindPipeline); F(vkCmdBindDescriptorSets);
  F(vkCmdPushConstants); F(vkCmdDispatch); F(vkCmdDispatchIndirect); F(vkCmdDispatchBase); F(vkCmdPipelineBarrier); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkDestroyPipeline);
  F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateSampler); F(vkCmdCopyBufferToImage); F(vkCmdCopyImageToBuffer);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); job = "memory";
  // One buffer for the results with the number of workgroups behind them, two for the copy, one for everything small: what the shaders read, what they write together, and the pictures on their way in and out
  enum { RESULT, FROM, TO, SMALL }; enum { IN_AT = 0, UNIFORM_AT = 16384, OUT_AT = 32768, IMAGE_AT = OUT_AT + 16 * OUT_WORDS, IMAGE_BYTES = IMAGE * IMAGE * 4, BACK_AT = IMAGE_AT + 4 * IMAGE_BYTES, PICS_AT = BACK_AT + 4 * IMAGE_BYTES };
  const VkDeviceSize bytes = (THREADS + GUARD) * 4, all[4] = {bytes + 256, COPY_BYTES, COPY_BYTES, PICS_AT + 85 * 64 * 64 * 4}; VkBuffer buf[4]; uint32_t *map[4]; VkMemoryRequirements mr; VkDeviceMemory m;
  for (int i = 0; i < 4; i++) {
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = all[i], .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    CHECK(vkCreateBuffer(d, &bc, 0, &buf[i])); vkGetBufferMemoryRequirements(d, buf[i], &mr);
    uint32_t type = ~0u; for (int want = 14; want >= 6; want -= 8) for (uint32_t k = 0; k < mp.memoryTypeCount && type == ~0u; k++) if (mr.memoryTypeBits >> k & 1 && (mp.memoryTypes[k].propertyFlags & want) == want) type = k;
    if (type == ~0u) { puts("no memory type for the results\nFAIL"); return 1; }
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = type}; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf[i], m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&map[i]));
  }
  uint32_t *small = map[SMALL], *result = map[RESULT], (*outs)[OUT_WORDS] = (void *)((char *)small + OUT_AT), (*back)[IMAGE * IMAGE] = (void *)((char *)small + BACK_AT);
  for (uint32_t i = 0; i < COPY_BYTES / 4; i++) map[FROM][i] = source(i);
  for (uint32_t i = 0; i < 4; i++) for (uint32_t k = 0; k < 1024; k++) { small[(IN_AT / 4) + i * 1024 + k] = word_in(i, k); if (k < 256) small[UNIFORM_AT / 4 + i * 1024 + k] = word_in(i + 4, k); }
  for (uint32_t i = 0; i < 4; i++) for (uint32_t k = 0; k < IMAGE * IMAGE; k++) small[IMAGE_AT / 4 + i * IMAGE * IMAGE + k] = k < IMAGE * 32 ? texel(i + 50, k % IMAGE, k / IMAGE) : 0;
  // Four pictures of 64, 128, 256 and 512 points a side to read, and four of 64 to write
  VkImage im[8]; VkImageView iv[8]; VkBufferImageCopy up[8], down[4]; VkImageMemoryBarrier ib[8]; VkDeviceSize pic = PICS_AT;
  for (uint32_t i = 0; i < 8; i++) {
    uint32_t side = i < 4 ? 64u << i : IMAGE; VkImageCreateInfo mi = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R32_UINT, .extent = {side, side, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
      .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | (i < 4 ? VK_IMAGE_USAGE_SAMPLED_BIT : VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT)}; CHECK(vkCreateImage(d, &mi, 0, &im[i])); vkGetImageMemoryRequirements(d, im[i], &mr);
    uint32_t type = 0; while (type < 31 && !(mr.memoryTypeBits >> type & 1)) type++;
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = type}; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageSubresourceRange sr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}; VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32_UINT, .subresourceRange = sr}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
    up[i] = (VkBufferImageCopy){i < 4 ? pic : IMAGE_AT + (i - 4) * IMAGE_BYTES, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {side, side, 1}};
    if (i < 4) { for (uint32_t k = 0; k < side * side; k++) small[pic / 4 + k] = texel(i, k % side, k / side); pic += side * side * 4; } else { down[i - 4] = up[i]; down[i - 4].bufferOffset = BACK_AT + (i - 4) * IMAGE_BYTES; }
    ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, ~0u, ~0u, im[i], sr};
  }
  VkSampler sa[2]; for (int i = 0; i < 2; i++) { VkSamplerAddressMode am = i ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT; VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .addressModeU = am, .addressModeV = am, .addressModeW = am}; CHECK(vkCreateSampler(d, &si, 0, &sa[i])); }
  static const struct { VkDescriptorType type; uint32_t count; } binds[9] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 4}, {VK_DESCRIPTOR_TYPE_SAMPLER, 2},
    {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4}};
  VkDescriptorSetLayoutBinding lb[9]; VkDescriptorPoolSize ps[9]; for (uint32_t i = 0; i < 9; i++) { lb[i] = (VkDescriptorSetLayoutBinding){i, binds[i].type, binds[i].count, VK_SHADER_STAGE_COMPUTE_BIT}; ps[i] = (VkDescriptorPoolSize){binds[i].type, binds[i].count}; }
  VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 9, .pBindings = lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  VkPushConstantRange pc = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(struct push)}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 9, .pPoolSizes = ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp));
  VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(d, &da, &ds));
  for (uint32_t i = 0; i < 9; i++) for (uint32_t k = 0; k < binds[i].count; k++) {
    VkDescriptorBufferInfo bi = {buf[i < 3 ? i : SMALL], 0, i ? COPY_BYTES : bytes}; if (i == 5) bi.offset = IN_AT + k * 4096, bi.range = (k + 1) * 1024; if (i == 6) bi.offset = UNIFORM_AT + k * 4096, bi.range = 1024; if (i == 7) bi.offset = OUT_AT + k * 4 * OUT_WORDS, bi.range = 4 * OUT_WORDS;
    VkDescriptorImageInfo ii = {i == 4 ? sa[k] : 0, i == 3 ? iv[k] : i == 8 ? iv[4 + k] : 0, VK_IMAGE_LAYOUT_GENERAL}; int image = i == 3 || i == 4 || i == 8;
    VkWriteDescriptorSet wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = i, .dstArrayElement = k, .descriptorCount = 1, .descriptorType = binds[i].type, .pBufferInfo = image ? 0 : &bi, .pImageInfo = image ? &ii : 0}; vkUpdateDescriptorSets(d, 1, &wr, 0, 0);
  }
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBuffer cb[2]; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 2}; CHECK(vkAllocateCommandBuffers(d, &ca, cb));
  VkCommandBufferBeginInfo b2 = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VkSubmitInfo su[2] = {{VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb[0]}, {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb[1]}};
  VkMemoryBarrier host = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, 0, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT}, to_shader = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT},
    to_copy = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, 0, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT};
  CHECK(vkBeginCommandBuffer(cb[0], &b2)); vkCmdPipelineBarrier(cb[0], VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 8, ib);
  for (int i = 0; i < 8; i++) vkCmdCopyBufferToImage(cb[0], buf[SMALL], im[i], VK_IMAGE_LAYOUT_GENERAL, 1, &up[i]);
  vkCmdPipelineBarrier(cb[0], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &to_shader, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cb[0])); CHECK(vkQueueSubmit(q, 1, &su[0], 0)); CHECK(vkQueueWaitIdle(q));
  VkShaderModule sm[KIND_COUNT]; for (int i = 0; i < KIND_COUNT; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = shaders[i].size, .pCode = shaders[i].code}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkSpecializationMapEntry me[3] = {{0, 0, 4}, {1, 4, 4}, {2, 8, 4}}; uint32_t *right = malloc(bytes); long total = 0, checked = 0; int skipped = 0;
  if (only_values) {
    static uint32_t right_outs[4][OUT_WORDS], right_images[4][IMAGE * IMAGE]; static const char *const how[3] = {"direct", "indirect", "shifted"}; static uint8_t seen[THREADS];
    printf("%s, right values with small workgroups%s%s\n", pp.deviceName, use.robustBufferAccess ? ", robust" : "", spoil ? ", one spoiled value per job" : "");
    for (unsigned j = 0; j < sizeof checks / sizeof *checks; j++) {
      job = checks[j].name; const enum kind kind = checks[j].kind; long wrong = 0, dispatches = 0, bad_jobs = 0; double start = now(); if (only && !strstr(job, only)) continue;
      if (kind == RESOURCES && !choose) { printf("%-44s left out, the driver cannot choose resources in the shader\n", job); skipped++; continue; }
      for (unsigned z = 0; z < sizeof sizes / sizeof *sizes; z++) {
        const uint32_t *local = sizes[z], size = local[0] * local[1] * local[2]; VkSpecializationInfo sp = {3, me, 12, local}; VkPipeline pipe;
        VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .flags = VK_PIPELINE_CREATE_DISPATCH_BASE, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm[kind], .pName = "main", .pSpecializationInfo = &sp}, .layout = pl};
        CHECK(vkCreateComputePipelines(d, 0, 1, &ci, 0, &pipe));
        for (unsigned k = 0; k < sizeof counts / sizeof *counts; k++) for (int mode = 0; mode < 3; mode++) {
          const uint32_t *count = counts[k], threads = count[0] * count[1] * count[2] * size; struct push push = {.spoil = spoil ? threads / 3 : ~0u}; if (mode == 2) memcpy(push.base, base, sizeof base);
          expect_values(kind, local, count, push.base, right, right_outs, right_images); memset(outs, 0, 16 * OUT_WORDS); memset(back, 0xff, 4 * IMAGE_BYTES); memcpy((char *)result + bytes, count, 12);
          for (uint32_t i = 0; i < threads; i++) result[i] = ~right[i]; for (uint32_t i = 0; i < GUARD; i++) result[threads + i] = 0xabcd0000 + i; // a value nobody wrote counts as wrong, one written behind the end too
          CHECK(vkBeginCommandBuffer(cb[1], &b2)); vkCmdBindPipeline(cb[1], VK_PIPELINE_BIND_POINT_COMPUTE, pipe); vkCmdBindDescriptorSets(cb[1], VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, 0); vkCmdPushConstants(cb[1], pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof push, &push);
          if (kind == RESOURCES) { for (int i = 4; i < 8; i++) vkCmdCopyBufferToImage(cb[1], buf[SMALL], im[i], VK_IMAGE_LAYOUT_GENERAL, 1, &up[i]); vkCmdPipelineBarrier(cb[1], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &to_shader, 0, 0, 0, 0); }
          if (mode == 1) vkCmdDispatchIndirect(cb[1], buf[RESULT], bytes); else if (mode == 2) vkCmdDispatchBase(cb[1], base[0], base[1], base[2], count[0], count[1], count[2]); else vkCmdDispatch(cb[1], count[0], count[1], count[2]);
          if (kind == RESOURCES) { vkCmdPipelineBarrier(cb[1], VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &to_copy, 0, 0, 0, 0); for (int i = 0; i < 4; i++) vkCmdCopyImageToBuffer(cb[1], im[4 + i], VK_IMAGE_LAYOUT_GENERAL, buf[SMALL], 1, &down[i]); }
          vkCmdPipelineBarrier(cb[1], VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cb[1])); CHECK(vkQueueSubmit(q, 1, &su[1], 0)); CHECK(vkQueueWaitIdle(q));
          long bad = 0; const char *where = "results"; uint32_t first = 0, got = 0, want = 0;
#define COMPARE(name, have, should, amount) for (uint32_t i_ = 0; i_ < (amount); i_++) if ((have)[i_] != (should)[i_] && !bad++) where = name, first = i_, got = (have)[i_], want = (should)[i_];
          if (kind == ATOMICS) { memset(seen, 0, threads); for (uint32_t i = 0; i < threads; i++) if ((result[i] >= threads || seen[result[i]]++) && !bad++) where = "tickets", first = i, got = result[i]; } else COMPARE("results", result, right, threads)
          for (uint32_t i = 0; i < GUARD; i++) if (result[threads + i] != 0xabcd0000 + i && !bad++) where = "behind the results", first = i, got = result[threads + i], want = 0xabcd0000 + i;
          COMPARE("written buffers", (uint32_t *)outs, (uint32_t *)right_outs, 4 * OUT_WORDS) checked += threads + 4 * OUT_WORDS; if (kind == RESOURCES) { COMPARE("written images", (uint32_t *)back, (uint32_t *)right_images, 4 * IMAGE * IMAGE) checked += 4 * IMAGE * IMAGE; }
          if (bad && bad_jobs++ < 5) printf("  wrong: %ux%ux%u threads, %ux%ux%u workgroups, %s: %ld in %u, first in %s at %u: %u, expected %u\n", local[0], local[1], local[2], count[0], count[1], count[2], how[mode], bad, threads, where, first, got, want);
          wrong += bad; dispatches++;
        }
        vkDestroyPipeline(d, pipe, 0);
      }
      printf("%-44s %ld jobs, %ld of them wrong, %ld wrong values, %.1f s\n", job, dispatches, bad_jobs, wrong, (now() - start) / 1000); total += wrong;
    }
    if (skipped) printf("%d parts left out\n", skipped);
    if (!checked) total = 1; printf("%ld values checked, %ld wrong\n%s\n", checked, checked ? total : 0, total ? "FAIL" : "OK"); _exit(total != 0);
  }
  printf("%s, %d timed runs per job, rounds %d%%%s%s%s\n", pp.deviceName, runs, percent, indirect ? ", indirect" : "", use.robustBufferAccess ? ", robust" : "", spoil ? ", one spoiled value per checked run" : "");
  for (unsigned j = 0; j < sizeof jobs / sizeof *jobs; j++) {
    job = jobs[j].name; const enum kind kind = jobs[j].kind; const uint32_t lx = jobs[j].x, ly = jobs[j].y; const int memory = kind == SCRATCH || kind == SHARED || kind == MEMORY; uint32_t threads = memory ? MEMORY_THREADS : THREADS, rounds = jobs[j].rounds * percent / 100; if (!rounds) rounds = 1;
    if (only && !strstr(job, only)) continue;
    if (lx * ly > l->maxComputeWorkGroupInvocations || lx > l->maxComputeWorkGroupSize[0] || ly > l->maxComputeWorkGroupSize[1]) { printf("%-36s left out, the driver does not allow this size\n", job); skipped++; continue; }
    // A square for 1 and for sizes with a height, a row of workgroups for the others, and several rows where one would be too long. 5 and 17 leave out a few threads at the end.
    uint32_t width = ly > 1 || lx == 1 ? (memory ? 512 : 1024) : lx < 16 || lx == 17 ? lx * 1024 : threads, groups[3] = {width / lx, threads / width / ly, 1}; threads = groups[0] * groups[1] * lx * ly; memcpy((char *)result + bytes, groups, sizeof groups);
    uint32_t local[3] = {lx, ly, 1}; VkSpecializationInfo sp = {3, me, 12, local}; VkPipeline pipe;
    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm[kind], .pName = "main", .pSpecializationInfo = &sp}, .layout = pl};
    CHECK(vkCreateComputePipelines(d, 0, 1, &ci, 0, &pipe)); expect(kind, lx << 16 | ly, rounds, threads, right);
    for (int s = 0; s < 2; s++) { // the second one is for the checked runs, and writes the wrong value of SPOIL=1
      CHECK(vkBeginCommandBuffer(cb[s], &b2)); vkCmdBindPipeline(cb[s], VK_PIPELINE_BIND_POINT_COMPUTE, pipe); vkCmdBindDescriptorSets(cb[s], VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, 0);
      struct push push = {width, rounds, s && spoil ? threads / 3 : ~0u}; vkCmdPushConstants(cb[s], pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof push, &push);
      if (indirect) vkCmdDispatchIndirect(cb[s], buf[RESULT], bytes); else vkCmdDispatch(cb[s], groups[0], groups[1], 1);
      vkCmdPipelineBarrier(cb[s], VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cb[s]));
    }
    // Timed runs in one go, after three that only wake the GPU up. Then the checked ones, more for memory, because threads that overwrite each other need not show up every time.
    double t[MAX_RUNS]; long bad = 0; int times = memory ? 5 : 1; uint32_t first = 0, got = 0, want = 0;
    for (int r = -3; r < runs; r++) { double s = now(); CHECK(vkQueueSubmit(q, 1, &su[0], 0)); CHECK(vkQueueWaitIdle(q)); if (r >= 0) t[r] = now() - s; }
    for (int r = 0; r < times; r++) {
      const uint32_t amount = kind == COPY ? COPY_BYTES / 4 : threads; uint32_t *have = kind == COPY ? map[TO] : result;
      for (uint32_t i = 0; i < amount; i++) have[i] = ~(kind == COPY ? source(i) : right[i]); // a value nobody wrote counts as wrong
      CHECK(vkQueueSubmit(q, 1, &su[1], 0)); CHECK(vkQueueWaitIdle(q));
      for (uint32_t i = 0; i < amount; i++) { uint32_t should = kind == COPY ? source(i) : right[i]; if (have[i] != should && !bad++) first = i, got = have[i], want = should; }
      checked += amount;
    }
    qsort(t, runs, sizeof *t, by_time); printf("%-36s best %7.3f ms, middle %7.3f ms, %ld wrong", job, t[0], t[runs / 2], bad);
    if (bad) printf(", first at %u: %u, expected %u", first, got, want); puts(""); total += bad; vkDestroyPipeline(d, pipe, 0);
  }
  if (skipped) printf("%d jobs left out\n", skipped);
  if (!checked) total = 1; printf("%ld values checked, %ld wrong\n%s\n", checked, checked ? total : 0, total ? "FAIL" : "OK"); _exit(total != 0);
}
