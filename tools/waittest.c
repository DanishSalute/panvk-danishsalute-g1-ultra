// Measures how late a thread notices that its work on the GPU is done, when other threads wait at the same time.
// usage: waittest <driver .so | libvulkan.so> [threads, 1 to 8] [rounds] [mode]
// Every round starts jobs of 1 to 4 ms, all threads wait for the end of theirs, and then the GPU rests for 6 to 12 ms, as at the end of a frame. Modes:
//   fence     (default) every thread submits a job of its own and waits for its fence
//   timeline  the same with a timeline semaphore for each thread
//   together  one job for all, and every thread waits for a fence of its own that is signalled right after it. Games do this when one thread waits to reuse
//             memory and another one to show the picture
// Prints the time from the end of the job (GPU timestamp) to the return of the wait. Without VK_EXT/KHR_calibrated_timestamps only the time from the submit.
// Ends with LATE if one of 100 waits or more was over 5 ms late. SPOIL=1 makes one of the threads sleep 20 ms now and then, the test must end with LATE then.
// With our driver, PANVK_KBASE_ONE_READER=0 lets every thread read the GPU's notifications for itself, as in older versions.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
static const uint32_t code[] =
#include "shaders/waittest.inc"
;
enum { MAX_THREADS = 8, MAX_ROUNDS = 2000 };
enum { FENCE, TIMELINE, TOGETHER };
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\nFAIL\n", #x, r_); _exit(1); } } while (0)
#define FUNCTIONS(X) X(vkGetDeviceQueue) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) X(vkAllocateMemory) X(vkBindBufferMemory) X(vkCreateDescriptorSetLayout) \
  X(vkCreatePipelineLayout) X(vkCreateShaderModule) X(vkCreateComputePipelines) X(vkCreateDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
  X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkResetCommandPool) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) \
  X(vkCmdPushConstants) X(vkCmdDispatch) X(vkCreateQueryPool) X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkQueueSubmit) X(vkCreateFence) \
  X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) X(vkWaitSemaphores) X(vkDeviceWaitIdle) X(vkDestroyDevice)
#define DECLARE(n) static PFN_##n n;
FUNCTIONS(DECLARE)
static PFN_vkGetCalibratedTimestampsEXT calibrated;
static VkDevice d; static VkQueue q; static VkPipeline pipe_; static VkPipelineLayout pl; static VkDescriptorSet set;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_barrier_t bar;
static int threads, rounds, mode, spoil; static uint32_t per_ms = 60000; static double period; static uint64_t mask = ~0ull;
static struct thread { int i; pthread_t t; VkCommandPool pool; VkCommandBuffer cmd; VkQueryPool query; VkFence fence; VkSemaphore sem; uint64_t value; double *late, *since; int n_late; } T[MAX_THREADS];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
static uint32_t random_(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; return *s ^= *s << 5; }

static void record(struct thread *t, double ms) {
  CHECK(vkResetCommandPool(d, t->pool, 0));
  VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; CHECK(vkBeginCommandBuffer(t->cmd, &bi));
  uint32_t push[2] = {(uint32_t)(per_ms * ms), t->i};
  vkCmdResetQueryPool(t->cmd, t->query, 0, 2); vkCmdWriteTimestamp(t->cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, t->query, 0);
  vkCmdBindPipeline(t->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_); vkCmdBindDescriptorSets(t->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &set, 0, 0);
  vkCmdPushConstants(t->cmd, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, push); vkCmdDispatch(t->cmd, 1, 1, 1);
  vkCmdWriteTimestamp(t->cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, t->query, 1); CHECK(vkEndCommandBuffer(t->cmd));
}
static int stamps(struct thread *t, uint64_t v[2]) { return vkGetQueryPoolResults(d, t->query, 0, 2, 16, v, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS; }
static void submit(struct thread *t, int with_job, VkFence fence) {
  VkTimelineSemaphoreSubmitInfo ti = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .signalSemaphoreValueCount = 1, .pSignalSemaphoreValues = &t->value};
  VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = with_job, .pCommandBuffers = &t->cmd};
  if (mode == TIMELINE && fence == VK_NULL_HANDLE) { si.pNext = &ti; si.signalSemaphoreCount = 1; si.pSignalSemaphores = &t->sem; }
  pthread_mutex_lock(&lock); CHECK(vkQueueSubmit(q, 1, &si, fence)); pthread_mutex_unlock(&lock);
}
static void *run(void *a) {
  struct thread *t = a; uint32_t s = 77 + t->i * 1234567;
  for (int r = 0; r < rounds; r++) {
    if (mode != TOGETHER || !t->i) record(t, 1 + (random_(&s) % 3000) / 1000.0);
    t->value = r + 1; pthread_barrier_wait(&bar);
    double start = now();
    if (mode == TOGETHER) { // the job of the first thread, then an empty submit for every thread
      if (!t->i) { submit(t, 1, VK_NULL_HANDLE); }
      pthread_barrier_wait(&bar); submit(t, 0, t->fence);
    } else submit(t, 1, mode == TIMELINE ? VK_NULL_HANDLE : t->fence);
    if (mode == TIMELINE) { VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, .semaphoreCount = 1, .pSemaphores = &t->sem, .pValues = &t->value}; CHECK(vkWaitSemaphores(d, &wi, 5000000000ull)); }
    else CHECK(vkWaitForFences(d, 1, &t->fence, 1, 5000000000ull));
    if (spoil && t->i == threads - 1 && r % 8 == 0) usleep(20000);
    double back = now(); t->since[r] = back - start;
    uint64_t v[2], both[2], error;
    // The GPU's clock and the processor's at the same moment, a little later. The time between is taken off again.
    VkCalibratedTimestampInfoEXT ci[2] = {{VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT, .timeDomain = VK_TIME_DOMAIN_DEVICE_EXT}, {VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_EXT, .timeDomain = VK_TIME_DOMAIN_CLOCK_MONOTONIC_EXT}};
    if (calibrated && stamps(mode == TOGETHER ? &T[0] : t, v) && calibrated(d, 2, ci, both, &error) == VK_SUCCESS)
      t->late[t->n_late++] = ((both[0] - v[1]) & mask) * period * 1e-6 - (both[1] * 1e-6 - back);
    if (mode != TIMELINE) CHECK(vkResetFences(d, 1, &t->fence));
    pthread_barrier_wait(&bar); // nobody records again before all have read the timestamps
    usleep(6000 + random_(&s) % 6000);
  }
  return 0;
}
static int order(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return (x > y) - (x < y); }
static int report(const char *what, double *v, int n) {
  int over1 = 0, over5 = 0; qsort(v, n, sizeof *v, order); for (int i = 0; i < n; i++) over1 += v[i] > 1, over5 += v[i] > 5;
  printf("%s: %d waits, median %.3f ms, 99%% %.3f, longest %.3f, over 1 ms %d, over 5 ms %d\n", what, n, v[n / 2], v[n * 99 / 100], v[n - 1], over1, over5); return over5 * 100 >= n;
}

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  threads = c > 2 ? atoi(a[2]) : 3; rounds = c > 3 ? atoi(a[3]) : 200; const char *m = c > 4 ? a[4] : "fence"; mode = !strcmp(m, "timeline") ? TIMELINE : !strcmp(m, "together") ? TOGETHER : FENCE;
  if (c < 2 || threads < 1 || threads > MAX_THREADS || rounds < 1 || rounds > MAX_ROUNDS) { puts("usage: waittest <driver> [threads, 1 to 8] [rounds] [fence | timeline | together]"); return 2; }
  spoil = getenv("SPOIL") && atoi(getenv("SPOIL"));
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr"); if (!gi) { puts("not a driver"); return 1; }
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceProperties pp; ((PFN_vkGetPhysicalDeviceProperties)gi(in, "vkGetPhysicalDeviceProperties"))(p, &pp); period = pp.limits.timestampPeriod;
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  VkQueueFamilyProperties fp[8]; n = 8; ((PFN_vkGetPhysicalDeviceQueueFamilyProperties)gi(in, "vkGetPhysicalDeviceQueueFamilyProperties"))(p, &n, fp); if (fp[0].timestampValidBits < 64) mask = (1ull << fp[0].timestampValidBits) - 1;
  static VkExtensionProperties ep[1024]; n = 1024; ((PFN_vkEnumerateDeviceExtensionProperties)gi(in, "vkEnumerateDeviceExtensionProperties"))(p, 0, &n, ep);
  const char *ext = 0; for (uint32_t i = 0; i < n; i++) if (!strcmp(ep[i].extensionName, "VK_EXT_calibrated_timestamps") || (!ext && !strcmp(ep[i].extensionName, "VK_KHR_calibrated_timestamps"))) ext = ep[i].extensionName;
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .timelineSemaphore = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f12, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = !!ext, .ppEnabledExtensionNames = &ext};
  CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
#define LOAD(n) n = (PFN_##n)gd(d, #n);
  FUNCTIONS(LOAD)
  if (ext && fp[0].timestampValidBits) calibrated = (void *)gd(d, strstr(ext, "KHR") ? "vkGetCalibratedTimestampsKHR" : "vkGetCalibratedTimestampsEXT");
  vkGetDeviceQueue(d, 0, 0, &q);

  VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 4096, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT}; VkBuffer b; CHECK(vkCreateBuffer(d, &bi, 0, &b));
  VkMemoryRequirements mr; vkGetBufferMemoryRequirements(d, b, &mr); VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = __builtin_ctz(mr.memoryTypeBits)};
  VkDeviceMemory mem; CHECK(vkAllocateMemory(d, &ma, 0, &mem)); CHECK(vkBindBufferMemory(d, b, mem, 0));
  VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}; VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb};
  VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &li, 0, &sl));
  VkPushConstantRange range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 8}; VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &range};
  CHECK(vkCreatePipelineLayout(d, &pi, 0, &pl));
  VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof code, .pCode = code}; VkShaderModule sm; CHECK(vkCreateShaderModule(d, &mi, 0, &sm));
  VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm, .pName = "main"}, .layout = pl};
  CHECK(vkCreateComputePipelines(d, 0, 1, &ci, 0, &pipe_));
  VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}; VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps}; VkDescriptorPool dpool; CHECK(vkCreateDescriptorPool(d, &dp, 0, &dpool));
  VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dpool, .descriptorSetCount = 1, .pSetLayouts = &sl}; CHECK(vkAllocateDescriptorSets(d, &da, &set));
  VkDescriptorBufferInfo bu = {b, 0, VK_WHOLE_SIZE}; VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bu}; vkUpdateDescriptorSets(d, 1, &w, 0, 0);
  for (int i = 0; i < threads; i++) {
    struct thread *t = &T[i]; t->i = i; t->late = malloc(rounds * 8); t->since = malloc(rounds * 8);
    VkCommandPoolCreateInfo cp = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &cp, 0, &t->pool));
    VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = t->pool, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca, &t->cmd));
    VkQueryPoolCreateInfo qp = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2}; CHECK(vkCreateQueryPool(d, &qp, 0, &t->query));
    VkFenceCreateInfo fc = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; CHECK(vkCreateFence(d, &fc, 0, &t->fence));
    VkSemaphoreTypeCreateInfo st = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE}; VkSemaphoreCreateInfo sc = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &st}; CHECK(vkCreateSemaphore(d, &sc, 0, &t->sem));
  }
  // How many rounds of the shader make a millisecond. The clock of the GPU follows the load, so this is only about right.
  double length = 0;
  for (int k = 0; k < 6; k++) {
    uint64_t v[2]; record(&T[0], 2); int keep = mode; mode = FENCE; submit(&T[0], 1, T[0].fence); mode = keep; CHECK(vkWaitForFences(d, 1, &T[0].fence, 1, 5000000000ull)); CHECK(vkResetFences(d, 1, &T[0].fence));
    if (!stamps(&T[0], v)) break;
    length = ((v[1] - v[0]) & mask) * period * 1e-6; if (length > 0.001 && k < 5) { double f = 2 / length; per_ms = per_ms * (f > 20 ? 20 : f < 0.05 ? 0.05 : f); } usleep(10000);
  }
  printf("%s, %d thread%s, %s, %d rounds, a job of 2 ms takes %.2f ms%s\n", pp.deviceName, threads, threads > 1 ? "s" : "", m, rounds, length, calibrated ? "" : ", no calibrated timestamps");
  pthread_barrier_init(&bar, 0, threads); double start = now();
  for (int i = 0; i < threads; i++) pthread_create(&T[i].t, 0, run, &T[i]);
  for (int i = 0; i < threads; i++) pthread_join(T[i].t, 0);
  double took = now() - start; int k = 0, bad; static double all[MAX_THREADS * MAX_ROUNDS];
  for (int i = 0; i < threads; i++) { memcpy(all + k, T[i].late, T[i].n_late * 8); k += T[i].n_late; }
  if (k) bad = report("from the end of the job to the return", all, k);
  int j = 0; for (int i = 0; i < threads; i++, j += rounds) memcpy(all + j, T[i].since, rounds * 8);
  int bad2 = report("from the submit to the return        ", all, j); if (!k) bad = 0, printf("the GPU's end is not known, %s\n", bad2 ? "so many long waits can be long jobs" : "see the line above");
  printf("%.1f s\n%s\n", took * 1e-3, bad ? "LATE" : "OK"); CHECK(vkDeviceWaitIdle(d)); vkDestroyDevice(d, 0); return bad;
}
