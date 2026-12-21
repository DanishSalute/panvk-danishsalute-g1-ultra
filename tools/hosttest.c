// Draws frames whose data the processor rewrites all the time, as games do: vertices, constants, storage buffers, textures, descriptors, push constants.
// Every pixel must show the sum of what the processor wrote for that frame. Old data, data that arrives late and a fence that comes too early all show.
// usage: hosttest <driver .so | libvulkan.so> [frames, 600] [frames in flight, 3] [draws, 40]
// Runs once for each kind of memory the processor can write. As soon as a fence says that a frame is done, its data is overwritten with garbage.
// EVENT=1: asks an event instead of the fence, as DXVK does for games that ask how far the GPU is. The event comes right after the draws and names no later stage.
// EVENT=2: the same, but the event names ALL_COMMANDS as the later stage.
// EVENT=3: waits for a timeline semaphore. EVENT=4: asks for its value again and again.
// THREAD=1: another thread on another processor core submits, at the very moment the command buffer is finished. DXVK works like that.
// BREAK=1: overwrites the data right after the submit instead, which is wrong on purpose. The test must then fail, also on a good driver.
// LATE=1: writes the data after the command buffer is finished, right before the submit. SHARED=1: all frames use one large buffer, so neighbours share cache lines.
#define _GNU_SOURCE
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 1280, H = 720, GX = 32, GY = 18, MAXF = 8, MAXD = 64 };
static int frame = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (frame %d)\nFAIL\n", #x, r_, frame); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/hosttest_vs.inc"
;
static const uint32_t fs[] =
#include "shaders/hosttest_fs.inc"
;
static uint32_t seed = 12345;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
static float half(uint16_t h) { int e = h >> 10 & 31; float m = (h & 1023) / 1024.0f; float v = e == 0 ? m / 16384 : (1 + m) * (e > 15 ? (float)(1 << (e - 15)) : 1.0f / (1 << (15 - e))); return h >> 15 ? -v : v; }
typedef struct { float x, y, n; } Vertex;
// The thread that submits. It spins, so that it starts within a few nanoseconds.
static struct { PFN_vkQueueSubmit submit; VkQueue q; const VkSubmitInfo *su; VkFence fe; int r; _Atomic int state; } job;
static void pin(int core) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(core, &s); sched_setaffinity(0, sizeof s, &s); }
static void *submitter(void *x) { pin(6); for (;;) { while (atomic_load_explicit(&job.state, memory_order_acquire) != 1); job.r = job.submit(job.q, 1, job.su, job.fe); atomic_store_explicit(&job.state, 2, memory_order_release); } return 0; }
// What one frame reads: vertices of all draws, then constants, storage and the texture
enum { VERTS = (GX + 1) * (GY + 1), V_SIZE = VERTS * sizeof(Vertex) };
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int frames = c > 2 ? atoi(a[2]) : 600, flight = c > 3 ? atoi(a[3]) : 3, draws = c > 4 ? atoi(a[4]) : 40, late = getenv("LATE") != 0, shared = getenv("SHARED") != 0, failed = 0; if (flight > MAXF) flight = MAXF; if (draws > MAXD) draws = MAXD;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .timelineSemaphore = 1}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &f12, .dynamicRendering = 1, .synchronization2 = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkFreeMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkDestroyBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkFlushMappedMemoryRanges); F(vkCreateShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer);
  F(vkCreateDescriptorPool); F(vkResetDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets); F(vkCreateSampler); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdBindDescriptorSets); F(vkCmdBindVertexBuffers); F(vkCmdBindIndexBuffer); F(vkCmdPushConstants); F(vkCmdDrawIndexed); F(vkCmdCopyImageToBuffer); F(vkCmdCopyBufferToImage); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCreateFence); F(vkWaitForFences); F(vkResetFences); F(vkCreateEvent); F(vkResetEvent); F(vkGetEventStatus); F(vkCmdSetEvent2); F(vkCreateSemaphore); F(vkWaitSemaphores); F(vkGetSemaphoreCounterValue); F(vkQueueSubmit2); int event = getenv("EVENT") ? atoi(getenv("EVENT")) : 0;
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); int thread = getenv("THREAD") != 0; if (thread) { job.submit = vkQueueSubmit; job.q = q; pthread_t t; pin(5); pthread_create(&t, 0, submitter, 0); pin(7); } VkMemoryRequirements mr; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; VkDeviceMemory m;
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkShaderModule sm[2]; for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof fs : sizeof vs, .pCode = i ? fs : vs}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkDescriptorSetLayoutBinding db[3] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_ALL_GRAPHICS}, {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL_GRAPHICS}, {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL_GRAPHICS}}; VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 3, .pBindings = db}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &dl, 0, &sl));
  struct { float value; uint32_t index, work; } push; VkPushConstantRange pc = {VK_SHADER_STAGE_ALL_GRAPHICS, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkFormat fm = VK_FORMAT_R16G16B16A16_SFLOAT;
  VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = sm[0], .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sm[1], .pName = "main"}};
  VkVertexInputBindingDescription vb = {0, sizeof(Vertex), 0}; VkVertexInputAttributeDescription va[2] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32_SFLOAT, 8}}; VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1, .pVertexBindingDescriptions = &vb, .vertexAttributeDescriptionCount = 2, .pVertexAttributeDescriptions = va};
  VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST}; VkViewport vp = {0, 0, W, H, 0, 1}; VkRect2D sr = {{0, 0}, {W, H}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1}; VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15, .blendEnable = 1, .srcColorBlendFactor = VK_BLEND_FACTOR_ONE, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE, .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at};
  VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm}; VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .layout = pl}; VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe));
  VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; VkSampler smp; CHECK(vkCreateSampler(d, &sc, 0, &smp));
  // Each frame in flight: a target, a small texture, a picture for the processor, pools and a fence
  struct { VkImage im[2]; VkImageView iv[2]; VkBuffer back; uint16_t *px; VkDescriptorPool dp; VkCommandPool cp; VkCommandBuffer cb; VkFence fe; VkEvent ev; int number; float want[4]; } s[MAXF] = {0};
  VkBuffer ib; uint16_t *ix; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = GX * GY * 12, .usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &ib)); vkGetBufferMemoryRequirements(d, ib, &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, ib, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&ix));
  for (int y = 0, k = 0; y < GY; y++) for (int x = 0; x < GX; x++) { int v = y * (GX + 1) + x; int t[6] = {v, v + 1, v + GX + 1, v + 1, v + GX + 2, v + GX + 1}; for (int i = 0; i < 6; i++) ix[k++] = t[i]; }
  for (int i = 0; i < flight; i++) {
    for (int k = 0; k < 2; k++) {
      VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = k ? VK_FORMAT_R8_UNORM : fm, .extent = {k ? 8 : W, k ? 8 : H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = k ? VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT : VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}; CHECK(vkCreateImage(d, &ci, 0, &s[i].im[k]));
      vkGetImageMemoryRequirements(d, s[i].im[k], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, s[i].im[k], m, 0)); VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = s[i].im[k], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = ci.format, .subresourceRange = {1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &s[i].iv[k]));
    }
    bc.size = W * H * 8; bc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; CHECK(vkCreateBuffer(d, &bc, 0, &s[i].back)); vkGetBufferMemoryRequirements(d, s[i].back, &mr); ma.allocationSize = mr.size; uint32_t t = 0; while (t < mp.memoryTypeCount && (!(mr.memoryTypeBits >> t & 1) || (mp.memoryTypes[t].propertyFlags & 14) != 14)) t++; ma.memoryTypeIndex = t < mp.memoryTypeCount ? t : TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, s[i].back, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&s[i].px));
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MAXD}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MAXD}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAXD}}; VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = MAXD, .poolSizeCount = 3, .pPoolSizes = ps}; CHECK(vkCreateDescriptorPool(d, &dp, 0, &s[i].dp));
    VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &s[i].cp)); VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = s[i].cp, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca, &s[i].cb)); VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; CHECK(vkCreateFence(d, &fi, 0, &s[i].fe)); VkEventCreateInfo ei = {VK_STRUCTURE_TYPE_EVENT_CREATE_INFO}; CHECK(vkCreateEvent(d, &ei, 0, &s[i].ev));
  }
  VkSemaphore tl; uint64_t tv = 0; VkSemaphoreTypeCreateInfo tt = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE}; VkSemaphoreCreateInfo tc0 = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &tt}; CHECK(vkCreateSemaphore(d, &tc0, 0, &tl)); uint64_t point[MAXF] = {0};
  // Constants of one draw need 256 bytes. With SHARED the frames lie right next to each other, 64 bytes of constants apart.
  size_t u_off = (size_t)V_SIZE * draws, s_off = u_off + 256 * draws, t_off = s_off + 16 * MAXD, one = (t_off + 64 + 255) & ~(size_t)255;
  for (uint32_t type = 0; type < mp.memoryTypeCount; type++) {
    uint32_t fl = mp.memoryTypes[type].propertyFlags; if (!(fl & 2) || fl & 0x20 /* protected */) continue; int seen = 0; for (uint32_t k = 0; k < type; k++) seen |= mp.memoryTypes[k].propertyFlags == fl; if (seen) continue;
    VkBuffer buf[MAXF]; uint8_t *mem[MAXF]; VkDeviceMemory bm[MAXF]; size_t base[MAXF]; int skip = 0;
    for (int i = 0; i < flight; i++) { if (shared && i) { buf[i] = buf[0]; mem[i] = mem[0] + one * i; base[i] = one * i; continue; } bc.size = shared ? one * flight : one; bc.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT; CHECK(vkCreateBuffer(d, &bc, 0, &buf[i])); vkGetBufferMemoryRequirements(d, buf[i], &mr); if (!(mr.memoryTypeBits >> type & 1)) { skip = 1; break; } ma.allocationSize = mr.size; ma.memoryTypeIndex = type; CHECK(vkAllocateMemory(d, &ma, 0, &bm[i])); CHECK(vkBindBufferMemory(d, buf[i], bm[i], 0)); CHECK(vkMapMemory(d, bm[i], 0, VK_WHOLE_SIZE, 0, (void **)&mem[i])); base[i] = 0; }
    if (skip) continue; int bad = 0, shown = 0; long long pixels = 0; for (int i = 0; i < flight; i++) s[i].number = -1;
    for (frame = 0; frame < frames + flight; frame++) {
      int i = frame % flight; uint8_t *w = mem[i];
      if (s[i].number >= 0) {
        if (event == 3) { VkSemaphoreWaitInfo sw = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, .semaphoreCount = 1, .pSemaphores = &tl, .pValues = &point[i]}; CHECK(vkWaitSemaphores(d, &sw, 5000000000ull)); memset(w, 0x3e, one); } else if (event == 4) { uint64_t v; do CHECK(vkGetSemaphoreCounterValue(d, tl, &v)); while (v < point[i]); memset(w, 0x3e, one); } else if (event) { while (vkGetEventStatus(d, s[i].ev) != VK_EVENT_SET); memset(w, 0x3e, one); } CHECK(vkWaitForFences(d, 1, &s[i].fe, 1, 5000000000ull)); if (event == 1 || event == 2) CHECK(vkResetEvent(d, s[i].ev)); memset(w, 0x3e, one); if (!(fl & 4)) { VkMappedMemoryRange r = {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, .memory = bm[shared ? 0 : i], .size = VK_WHOLE_SIZE}; CHECK(vkFlushMappedMemoryRanges(d, 1, &r)); } CHECK(vkResetFences(d, 1, &s[i].fe));
        uint64_t first; memcpy(&first, s[i].px, 8); int off = 0, x0 = W, x1 = 0, y0 = H, y1 = 0; float got[4] = {0}; uint16_t *px = s[i].px; int ok = 1; for (int k = 0; k < 4; k++) { float v = half(px[k]); if (v < s[i].want[k] - 0.5f || v > s[i].want[k] + 0.5f) ok = 0; }
        // The first pixel decides what is right only if it is right itself
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint64_t v; memcpy(&v, px + (y * W + x) * 4, 8); if (ok && v == first) continue; int wrong = 0; for (int k = 0; k < 4; k++) { float g = half(px[(y * W + x) * 4 + k]); if (g < s[i].want[k] - 0.5f || g > s[i].want[k] + 0.5f) wrong = 1; } if (!wrong) continue; if (!off) for (int k = 0; k < 4; k++) got[k] = half(px[(y * W + x) * 4 + k]); off++; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
        if (off) { bad++; pixels += off; if (shown++ < 4) printf("  frame %d: %d pixels wrong, x %d to %d, y %d to %d, first has %g %g %g %g, should be %g %g %g %g\n", s[i].number, off, x0, x1, y0, y1, got[0], got[1], got[2], got[3], s[i].want[0], s[i].want[1], s[i].want[2], s[i].want[3]); }
        s[i].number = -1;
      }
      if (frame >= frames) continue;
      // The numbers of this frame
      static float val[MAXD][5]; float sv[MAXD][2], uv[MAXD][2]; int tex = 1 + rnd(9); memset(s[i].want, 0, sizeof s[i].want); int work = rnd(3) ? 0 : rnd(300);
      for (int k = 0; k < draws; k++) { for (int z = 0; z < 2; z++) { val[k][z] = 1 + rnd(9); uv[k][z] = 1 + rnd(9); sv[k][z] = 1 + rnd(9); } s[i].want[0] += val[k][0] + val[k][1]; s[i].want[1] += uv[k][0] + uv[k][1]; s[i].want[2] += sv[k][0] + sv[k][1]; s[i].want[3] += tex; }
      uint32_t place = seed;
#define WRITE() do { seed = place; for (int k = 0; k < draws; k++) { Vertex *v = (Vertex *)(w + (size_t)V_SIZE * k); for (int y = 0; y <= GY; y++) for (int x = 0; x <= GX; x++) { float jx = x > 0 && x < GX ? (rnd(100) - 50.0f) / 4000 : 0, jy = y > 0 && y < GY ? (rnd(100) - 50.0f) / 2500 : 0; *v++ = (Vertex){x * 2.2f / GX - 1.1f + jx, y * 2.2f / GY - 1.1f + jy, val[k][0]}; } \
        float *u = (float *)(w + u_off + 256 * k); u[0] = uv[k][0]; u[1] = uv[k][1]; float *b = (float *)(w + s_off + 16 * k); b[0] = sv[k][0]; b[1] = sv[k][1]; } memset(w + t_off, tex, 64); if (!(fl & 4)) { VkMappedMemoryRange r = {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, .memory = bm[shared ? 0 : i], .size = VK_WHOLE_SIZE}; CHECK(vkFlushMappedMemoryRanges(d, 1, &r)); } } while (0)
      if (!late) WRITE();
      CHECK(vkResetDescriptorPool(d, s[i].dp, 0)); CHECK(vkResetCommandPool(d, s[i].cp, 0)); VkCommandBuffer cb = s[i].cb; VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; CHECK(vkBeginCommandBuffer(cb, &bi));
      VkImageMemoryBarrier b[2] = {{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = s[i].im[0], .subresourceRange = {1, 0, 1, 0, 1}}, {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = s[i].im[1], .subresourceRange = {1, 0, 1, 0, 1}}};
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 2, b); VkBufferImageCopy tc = {.bufferOffset = base[i] + t_off, .imageSubresource = {1, 0, 0, 1}, .imageExtent = {8, 8, 1}}; vkCmdCopyBufferToImage(cb, buf[i], s[i].im[1], VK_IMAGE_LAYOUT_GENERAL, 1, &tc);
      VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_SHADER_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &mb, 0, 0, 0, 0);
      VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = s[i].iv[0], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {W, H}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra}; vkCmdBeginRendering(cb, &rn); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); vkCmdBindIndexBuffer(cb, ib, 0, VK_INDEX_TYPE_UINT16);
      for (int k = 0; k < draws; k++) {
        VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = s[i].dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(d, &da, &ds)); VkDescriptorBufferInfo bu = {buf[i], base[i] + u_off + 256 * k, 16}, bs = {buf[i], base[i] + s_off, 16 * MAXD}; VkDescriptorImageInfo it = {smp, s[i].iv[1], VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet wd[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .pBufferInfo = &bu}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = 1, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bs}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = 2, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &it}}; vkUpdateDescriptorSets(d, 3, wd, 0, 0);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &ds, 0, 0); VkDeviceSize vo = base[i] + (size_t)V_SIZE * k; vkCmdBindVertexBuffers(cb, 0, 1, &buf[i], &vo); push.value = val[k][1]; push.index = k; push.work = work; vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_ALL_GRAPHICS, 0, sizeof push, &push); vkCmdDrawIndexed(cb, GX * GY * 6, 1, 0, 0, 0);
      }
      vkCmdEndRendering(cb);
      if (event == 1 || event == 2) { VkMemoryBarrier2 eb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, .dstStageMask = event == 2 ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : 0}; VkDependencyInfo dp = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &eb}; vkCmdSetEvent2(cb, s[i].ev, &dp); }
      mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, 0, 0, 0);
      VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cb, s[i].im[0], VK_IMAGE_LAYOUT_GENERAL, s[i].back, 1, &co); mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, 0, 0, 0);
      CHECK(vkEndCommandBuffer(cb));
      if (late) WRITE();
      VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; if (event > 2) { point[i] = ++tv; VkCommandBufferSubmitInfo cs = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = cb}; VkSemaphoreSubmitInfo sg = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = tl, .value = tv, .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT}; VkSubmitInfo2 s2 = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2, .commandBufferInfoCount = 1, .pCommandBufferInfos = &cs, .signalSemaphoreInfoCount = 1, .pSignalSemaphoreInfos = &sg}; CHECK(vkQueueSubmit2(q, 1, &s2, s[i].fe)); }
      else if (thread) { job.su = &su; job.fe = s[i].fe; atomic_store_explicit(&job.state, 1, memory_order_release); while (atomic_load_explicit(&job.state, memory_order_acquire) != 2); atomic_store(&job.state, 0); CHECK(job.r); }
      else CHECK(vkQueueSubmit(q, 1, &su, s[i].fe)); s[i].number = frame; if (getenv("BREAK")) memset(w, 0, u_off);
    }
    CHECK(vkQueueWaitIdle(q)); for (int i = 0; i < (shared ? 1 : flight); i++) { vkDestroyBuffer(d, buf[i], 0); vkFreeMemory(d, bm[i], 0); }
    printf("memory type %u (%s%s%s): %d of %d frames wrong, %lld pixels\n", type, fl & 1 ? "device local, " : "", fl & 8 ? "cached" : "not cached", fl & 4 ? ", coherent" : ", flushed by hand", bad, frames, pixels); failed += bad;
  }
  puts(failed ? "FAIL" : "OK"); _exit(failed != 0);
}
