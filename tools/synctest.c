// Random chains of compute, pixel, vertex and copy work on a few buffers and images, with only the barriers Vulkan asks for.
// usage: synctest <driver .so | libvulkan.so> [rounds] [first seed] [steps per round]     Every round has its own seed, printed when it fails.
// NOSTORE=1 leaves out pixel shaders that write buffers, because the driver may wait more from the first one on.
// SECOND=1 records some of the work in secondary command buffers.
// The processor calculates the same chain. A wait or cache flush the driver leaves out shows up as a wrong number.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 64, WORDS = SIDE * SIDE, BUFS = 4, IMGS = 4, RES = BUFS + IMGS, MAX_CMDS = 64 };
#define CODE(name, file) static const uint32_t name[] =
CODE(c_compute, 0)
#include "shaders/synctest_compute.inc"
;
CODE(v_full, 0)
#include "shaders/synctest_vs_full.inc"
;
CODE(v_texture, 0)
#include "shaders/synctest_vs_texture.inc"
;
CODE(v_attribute, 0)
#include "shaders/synctest_vs_attribute.inc"
;
CODE(f_flat, 0)
#include "shaders/synctest_fs_flat.inc"
;
CODE(f_buffer, 0)
#include "shaders/synctest_fs_buffer.inc"
;
CODE(f_texture, 0)
#include "shaders/synctest_fs_texture.inc"
;
CODE(f_store, 0)
#include "shaders/synctest_fs_store.inc"
;
static unsigned seed; static int step = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (seed %u, step %d)\nFAIL\n", #x, r_, seed, step); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static unsigned state; static unsigned rnd(unsigned n) { state = state * 1664525u + 1013904223u; return (state >> 8) % n; }
enum op { COMPUTE, DRAW_STORE, DRAW_BUFFER, DRAW_TEXTURE, POINTS_TEXTURE, POINTS_ATTRIBUTE, COPY_BUFFER, COPY_TO_IMAGE, COPY_TO_BUFFER, CLEAR_PASS, DRAW_LINEAR, OPS };
static const char *op_name[OPS] = {"compute", "pixels write a buffer", "pixels read a buffer", "pixels read an image", "vertices read an image", "vertices read a buffer", "copy buffer", "copy buffer to image", "copy image to buffer", "clear", "pixels draw into the memory of a buffer"};

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  int rounds = c > 2 ? atoi(a[2]) : 100, steps = c > 4 ? atoi(a[4]) : 40; unsigned first = c > 3 ? atoi(a[3]) : 1;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1, .synchronization2 = 1};
  VkPhysicalDeviceFeatures ft = {.fragmentStoresAndAtomics = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &ft};
  VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateSampler);
  F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout);
  F(vkCreateGraphicsPipelines); F(vkCreateComputePipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers);
  F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier2); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline);
  F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdDispatch); F(vkCmdBindVertexBuffers); F(vkCmdCopyBuffer); F(vkCmdCopyBufferToImage); F(vkCmdCopyImageToBuffer);
  F(vkCmdBindDescriptorSets); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCreateDescriptorSetLayout); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m;
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  int nostore = getenv("NOSTORE") != 0; F(vkGetImageSubresourceLayout); VkImage lin[BUFS]; VkImageView lv[BUFS]; // linear images in the same memory as the buffers
  VkBuffer buf[BUFS + 2]; uint32_t *map[BUFS + 2]; // the last two: start values and results for all resources
  for (int i = 0; i < BUFS + 2; i++) {
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = WORDS * 4 * (i < BUFS ? 1 : RES), .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    CHECK(vkCreateBuffer(d, &bc, 0, &buf[i])); vkGetBufferMemoryRequirements(d, buf[i], &mr);
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, i < BUFS ? 1 : 6)};
    if (i < BUFS) {
      VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .flags = VK_IMAGE_CREATE_ALIAS_BIT, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R32_UINT, .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
        .tiling = VK_IMAGE_TILING_LINEAR, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, .initialLayout = VK_IMAGE_LAYOUT_PREINITIALIZED}; VkMemoryRequirements lr; CHECK(vkCreateImage(d, &ci, 0, &lin[i])); vkGetImageMemoryRequirements(d, lin[i], &lr);
      VkImageSubresource is = {1}; VkSubresourceLayout la; vkGetImageSubresourceLayout(d, lin[i], &is, &la); if (la.offset || la.rowPitch != SIDE * 4) { printf("linear images start at %d with %d bytes per row\nFAIL\n", (int)la.offset, (int)la.rowPitch); return 1; }
      if (lr.size > ma.allocationSize) ma.allocationSize = lr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits & lr.memoryTypeBits, 1);
    }
    CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, buf[i], m, 0));
    if (i < BUFS) { CHECK(vkBindImageMemory(d, lin[i], m, 0)); VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = lin[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32_UINT, .subresourceRange = {1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &lv[i])); }
    if (i >= BUFS) CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&map[i]));
  }
  VkImage im[IMGS]; VkImageView iv[IMGS];
  for (int i = 0; i < IMGS; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R32_UINT, .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
      .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
    CHECK(vkCreateImage(d, &ci, 0, &im[i])); vkGetImageMemoryRequirements(d, im[i], &mr);
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)}; CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32_UINT, .subresourceRange = {1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  VkSampler sm; VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; CHECK(vkCreateSampler(d, &sc, 0, &sm));
  // One descriptor set for each combination of input buffer, output buffer and input image
  const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
  VkDescriptorSetLayoutBinding lb[3] = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages}, {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages}, {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, stages}};
  VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 3, .pBindings = lb}; VkDescriptorSetLayout sl; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl));
  enum { SETS = BUFS * BUFS * IMGS }; VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SETS * 2}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SETS}};
  VkDescriptorPoolCreateInfo dc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = SETS, .poolSizeCount = 2, .pPoolSizes = ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &dc, 0, &dp));
  VkDescriptorSet ds[SETS];
  for (int i = 0; i < SETS; i++) {
    VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl}; CHECK(vkAllocateDescriptorSets(d, &da, &ds[i]));
    VkDescriptorBufferInfo bi[2] = {{buf[i % BUFS], 0, VK_WHOLE_SIZE}, {buf[i / BUFS % BUFS], 0, VK_WHOLE_SIZE}}; VkDescriptorImageInfo ii = {sm, iv[i / BUFS / BUFS], VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds[i], .descriptorCount = 2, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = bi}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds[i], .dstBinding = 2, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii}};
    vkUpdateDescriptorSets(d, 2, w, 0, 0);
  }
  VkPushConstantRange pc = {stages, 0, 8}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkPipeline pipe[OPS] = {0};
#define MODULE(code) ({ VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof code, .pCode = code}; VkShaderModule s_; CHECK(vkCreateShaderModule(d, &si, 0, &s_)); s_; })
  VkComputePipelineCreateInfo cpi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = MODULE(c_compute), .pName = "main"}, .layout = pl}; CHECK(vkCreateComputePipelines(d, 0, 1, &cpi, 0, &pipe[COMPUTE]));
  struct { enum op op; VkShaderModule v, f; } gfx[] = {{DRAW_STORE, MODULE(v_full), MODULE(f_store)}, {DRAW_BUFFER, MODULE(v_full), MODULE(f_buffer)}, {DRAW_TEXTURE, MODULE(v_full), MODULE(f_texture)}, {POINTS_TEXTURE, MODULE(v_texture), MODULE(f_flat)}, {POINTS_ATTRIBUTE, MODULE(v_attribute), MODULE(f_flat)}, {DRAW_LINEAR, MODULE(v_full), MODULE(f_buffer)}};
  for (int i = 0; i < 6; i++) {
    int points = gfx[i].op == POINTS_TEXTURE || gfx[i].op == POINTS_ATTRIBUTE, attr = gfx[i].op == POINTS_ATTRIBUTE;
    VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = gfx[i].v, .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = gfx[i].f, .pName = "main"}};
    VkVertexInputBindingDescription vb[2] = {{0, 4, VK_VERTEX_INPUT_RATE_VERTEX}, {1, 0, VK_VERTEX_INPUT_RATE_VERTEX}}; VkVertexInputAttributeDescription va[2] = {{0, 0, VK_FORMAT_R32_UINT, 0}, {1, 1, VK_FORMAT_R32_UINT, 0}};
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = attr * 2, .pVertexBindingDescriptions = vb, .vertexAttributeDescriptionCount = attr * 2, .pVertexAttributeDescriptions = va};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = points ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp = {0, 0, SIDE, SIDE, 0, 1}; VkRect2D sr = {{0, 0}, {SIDE, SIDE}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineColorBlendAttachmentState cb = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &cb};
    VkFormat fm = VK_FORMAT_R32_UINT; VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .layout = pl}; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[gfx[i].op]));
  }
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBuffer cb[MAX_CMDS]; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = MAX_CMDS}; CHECK(vkAllocateCommandBuffers(d, &ca, cb));

  VkCommandBuffer sec[256], inner = 0; int second = getenv("SECOND") != 0, inside = 0; F(vkCmdExecuteCommands); ca.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY; ca.commandBufferCount = 256; if (second) CHECK(vkAllocateCommandBuffers(d, &ca, sec));
  static uint32_t model[RES][WORDS]; int failed = 0;
  // What the next use of a resource has to wait for
  struct { VkPipelineStageFlags2 wstage, rstages, seen; VkAccessFlags2 waccess; } st[RES];
  for (int round = 0; round < rounds; round++) {
    seed = first + round; state = seed * 7919u; enum op log[4096]; int nlog = 0, next = -1, last = -1;
    for (int i = 0; i < RES; i++) for (int w = 0; w < WORDS; w++) model[i][w] = map[BUFS][i * WORDS + w] = w * 7u + i * 100000u + seed;
    CHECK(vkResetCommandPool(d, cp, 0)); int used = 0, sent = 0; inside = 0; VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb[0], &bi));
#define NOW (inner ? inner : cb[used])
    const VkPipelineStageFlags2 copy = VK_PIPELINE_STAGE_2_COPY_BIT; const VkAccessFlags2 cw = VK_ACCESS_2_TRANSFER_WRITE_BIT, cr = VK_ACCESS_2_TRANSFER_READ_BIT;
    VkImageMemoryBarrier2 ib[IMGS]; for (int i = 0; i < IMGS; i++) ib[i] = (VkImageMemoryBarrier2){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, 0, 0, 0, copy, cw, 0, VK_IMAGE_LAYOUT_GENERAL, 0, 0, im[i], {1, 0, 1, 0, 1}};
    VkDependencyInfo dep = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = IMGS, .pImageMemoryBarriers = ib}; vkCmdPipelineBarrier2(NOW, &dep);
    if (!round) { for (int i = 0; i < BUFS; i++) ib[i] = (VkImageMemoryBarrier2){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, 0, 0, 0, copy, cw, VK_IMAGE_LAYOUT_PREINITIALIZED, VK_IMAGE_LAYOUT_GENERAL, 0, 0, lin[i], {1, 0, 1, 0, 1}}; vkCmdPipelineBarrier2(NOW, &dep); }
    for (int i = 0; i < RES; i++) {
      if (i < BUFS) { VkBufferCopy r = {i * WORDS * 4, 0, WORDS * 4}; vkCmdCopyBuffer(NOW, buf[BUFS], buf[i], 1, &r); }
      else { VkBufferImageCopy r = {.bufferOffset = i * WORDS * 4, .imageSubresource = {1, 0, 0, 1}, .imageExtent = {SIDE, SIDE, 1}}; vkCmdCopyBufferToImage(NOW, buf[BUFS], im[i - BUFS], VK_IMAGE_LAYOUT_GENERAL, 1, &r); }
      st[i].wstage = copy; st[i].waccess = cw; st[i].rstages = st[i].seen = 0;
    }
    for (step = 0; step <= steps; step++) {
      if (step && used + 2 < MAX_CMDS && rnd(6) == 0) { // next command buffer, sometimes also a new submission
        CHECK(vkEndCommandBuffer(NOW)); used++; if (rnd(2)) { VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = used - sent, .pCommandBuffers = cb + sent}; CHECK(vkQueueSubmit(q, 1, &si, 0)); sent = used; }
        CHECK(vkBeginCommandBuffer(NOW, &bi));
      }
      // Uses of this step: resource, stage, access, writes or not
      struct { int r; VkPipelineStageFlags2 stage; VkAccessFlags2 access; int write; } use[RES + 1]; int nu = 0;
#define READ(r_, s_, a_) (use[nu].r = r_, use[nu].stage = s_, use[nu].access = a_, use[nu++].write = 0)
#define WRITE(r_, s_, a_) (use[nu].r = r_, use[nu].stage = s_, use[nu].access = a_, use[nu++].write = 1)
      enum op op = rnd(OPS); if (op == DRAW_STORE && nostore) op = DRAW_BUFFER; int s = rnd(BUFS), t = (s + 1 + rnd(BUFS - 1)) % BUFS, i = rnd(IMGS), j = (i + 1 + rnd(IMGS - 1)) % IMGS; struct { uint32_t add, work; } pu = {rnd(1000), rnd(4) ? 0 : rnd(400)};
      // Vertices read what slow pixels just drew. By chance that is rare, and it is where a driver that starts vertex work early goes wrong.
      if (next >= 0) { op = POINTS_ATTRIBUTE; s = next; t = (s + 1) % BUFS; next = -1; } else if (second && op == POINTS_TEXTURE && last >= 0 && rnd(4)) i = last, j = (i + 1) % IMGS; else if (op == DRAW_LINEAR && rnd(4)) { next = t; pu.work = 20000 + rnd(40000); }
      if (second && (op == DRAW_BUFFER || op == DRAW_TEXTURE)) { last = j; pu.work = 20000 + rnd(40000); } else if (op != DRAW_LINEAR) last = -1;
      const VkPipelineStageFlags2 cs = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, fs = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, vs = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, co = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
      const VkAccessFlags2 sr = VK_ACCESS_2_SHADER_STORAGE_READ_BIT, sw = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, tr = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, at = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
      if (step == steps) for (int r = 0; r < RES; r++) READ(r, copy, cr);
      else switch (op) {
        case COMPUTE: READ(s, cs, sr); WRITE(t, cs, sw); break;
        case DRAW_STORE: READ(s, fs, sr); WRITE(t, fs, sw); WRITE(BUFS + j, co, at); break;
        case DRAW_BUFFER: READ(s, fs, sr); WRITE(BUFS + j, co, at); break;
        case DRAW_LINEAR: READ(s, fs, sr); WRITE(t, co, at); break;
        case DRAW_TEXTURE: READ(BUFS + i, fs, tr); WRITE(BUFS + j, co, at); break;
        case POINTS_TEXTURE: READ(BUFS + i, vs, tr); WRITE(BUFS + j, co, at); break;
        case POINTS_ATTRIBUTE: READ(s, VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT, VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT); WRITE(BUFS + j, co, at); break;
        case COPY_BUFFER: READ(s, copy, cr); WRITE(t, copy, cw); break;
        case COPY_TO_IMAGE: READ(s, copy, cr); WRITE(BUFS + j, copy, cw); break;
        case COPY_TO_BUFFER: READ(BUFS + i, copy, cr); WRITE(t, copy, cw); break;
        default: WRITE(BUFS + j, co, at); break;
      }
      VkMemoryBarrier2 all = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; VkBufferMemoryBarrier2 bb[RES]; VkImageMemoryBarrier2 ibs[RES]; int nb = 0, ni = 0, global = rnd(3) == 0, wide = rnd(3) == 0;
      for (int u = 0; u < nu; u++) {
        int r = use[u].r; VkPipelineStageFlags2 src; VkAccessFlags2 sa;
        if (use[u].write) { src = st[r].wstage | st[r].rstages; sa = st[r].waccess; st[r].wstage = use[u].stage; st[r].waccess = use[u].access; st[r].rstages = st[r].seen = 0; }
        else { st[r].rstages |= use[u].stage; if (st[r].seen & use[u].stage) continue; src = st[r].wstage; sa = st[r].waccess; st[r].seen |= use[u].stage; }
        if (global) { all.srcStageMask |= src; all.srcAccessMask |= sa; all.dstStageMask |= use[u].stage; all.dstAccessMask |= use[u].access; }
        else if (r < BUFS) bb[nb++] = (VkBufferMemoryBarrier2){VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, 0, src, sa, use[u].stage, use[u].access, 0, 0, buf[r], 0, VK_WHOLE_SIZE};
        else ibs[ni++] = (VkImageMemoryBarrier2){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, 0, src, sa, use[u].stage, use[u].access, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, 0, 0, im[r - BUFS], {1, 0, 1, 0, 1}};
      }
      if (wide) { all.srcStageMask |= all.srcStageMask ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : 0; for (int u = 0; u < nb; u++) bb[u].srcStageMask = bb[u].dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; for (int u = 0; u < ni; u++) ibs[u].srcStageMask = ibs[u].dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; }
      VkDependencyInfo de = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = all.srcStageMask != 0, .pMemoryBarriers = &all, .bufferMemoryBarrierCount = nb, .pBufferMemoryBarriers = bb, .imageMemoryBarrierCount = ni, .pImageMemoryBarriers = ibs};
      if (all.srcStageMask || nb || ni) vkCmdPipelineBarrier2(NOW, &de);
      if (step == steps) break;
      log[nlog++ & 4095] = op;
      if (second && inside < 256 && rnd(2)) {
        VkCommandBufferInheritanceInfo ih = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO}; VkCommandBufferBeginInfo sb = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .pInheritanceInfo = &ih}; inner = sec[inside++]; CHECK(vkBeginCommandBuffer(inner, &sb));
      }

      uint32_t *from = model[s], *to = model[BUFS + j]; int pass = (op >= DRAW_STORE && op <= POINTS_ATTRIBUTE) || op == DRAW_LINEAR; int points = op == POINTS_TEXTURE || op == POINTS_ATTRIBUTE;
      if (op == COMPUTE || pass) {
        VkPipelineBindPoint bp = pass ? VK_PIPELINE_BIND_POINT_GRAPHICS : VK_PIPELINE_BIND_POINT_COMPUTE; vkCmdBindPipeline(NOW, bp, pipe[op]); vkCmdBindDescriptorSets(NOW, bp, pl, 0, 1, &ds[s + t * BUFS + i * BUFS * BUFS], 0, 0); vkCmdPushConstants(NOW, pl, stages, 0, 8, &pu);
        if (op == DRAW_TEXTURE || op == POINTS_TEXTURE) from = model[BUFS + i];
        if (op == COMPUTE || op == DRAW_LINEAR) to = model[t];
        static uint32_t tmp[WORDS]; for (int w = 0; w < WORDS; w++) tmp[w] = from[w] * 3 + pu.add;
        if (op == DRAW_STORE) memcpy(model[t], tmp, sizeof tmp);
        for (int w = 0, x = points ? from[0] & 63 : 0; w < WORDS; w++) to[w ^ x] = tmp[w];
      }
      if (op == COMPUTE) vkCmdDispatch(NOW, WORDS / 64, 1, 1);
      if (op == CLEAR_PASS) for (int w = 0; w < WORDS; w++) to[w] = pu.add;
      if (pass || op == CLEAR_PASS) {
        VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = op == DRAW_LINEAR ? lv[t] : iv[j], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue.color.uint32 = {pu.add}};
        VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {SIDE, SIDE}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra}; vkCmdBeginRendering(NOW, &ri);
        if (op == POINTS_ATTRIBUTE) { VkDeviceSize zero[2] = {0}; VkBuffer both[2] = {buf[s], buf[s]}; vkCmdBindVertexBuffers(NOW, 0, 2, both, zero); }
        if (pass) vkCmdDraw(NOW, points ? WORDS : 3, 1, 0, 0);
        vkCmdEndRendering(NOW);
      }
      VkBufferImageCopy ir = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {SIDE, SIDE, 1}}; VkBufferCopy br = {0, 0, WORDS * 4};
      if (op == COPY_BUFFER) { vkCmdCopyBuffer(NOW, buf[s], buf[t], 1, &br); memcpy(model[t], model[s], WORDS * 4); }
      if (op == COPY_TO_IMAGE) { vkCmdCopyBufferToImage(NOW, buf[s], im[j], VK_IMAGE_LAYOUT_GENERAL, 1, &ir); memcpy(model[BUFS + j], model[s], WORDS * 4); }
      if (op == COPY_TO_BUFFER) { vkCmdCopyImageToBuffer(NOW, im[i], VK_IMAGE_LAYOUT_GENERAL, buf[t], 1, &ir); memcpy(model[t], model[BUFS + i], WORDS * 4); }
      if (inner) { VkCommandBuffer done = inner; CHECK(vkEndCommandBuffer(inner)); inner = 0; vkCmdExecuteCommands(NOW, 1, &done); }
    }
    for (int i = 0; i < RES; i++) {
      if (i < BUFS) { VkBufferCopy r = {0, i * WORDS * 4, WORDS * 4}; vkCmdCopyBuffer(NOW, buf[i], buf[BUFS + 1], 1, &r); }
      else { VkBufferImageCopy r = {.bufferOffset = i * WORDS * 4, .imageSubresource = {1, 0, 0, 1}, .imageExtent = {SIDE, SIDE, 1}}; vkCmdCopyImageToBuffer(NOW, im[i - BUFS], VK_IMAGE_LAYOUT_GENERAL, buf[BUFS + 1], 1, &r); }
    }
    VkMemoryBarrier2 hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, 0, copy, cw, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT}; VkDependencyInfo hd = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &hb}; vkCmdPipelineBarrier2(NOW, &hd);
    CHECK(vkEndCommandBuffer(NOW)); used++; VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = used - sent, .pCommandBuffers = cb + sent}; CHECK(vkQueueSubmit(q, 1, &si, 0)); CHECK(vkQueueWaitIdle(q));
    long bad = 0; int res = -1, word = 0; for (int i = 0; i < RES; i++) for (int w = 0; w < WORDS; w++) if (map[BUFS + 1][i * WORDS + w] != model[i][w] && !bad++) res = i, word = w;
    if (bad) { printf("seed %u: %ld wrong numbers, first in %s %d at %d: %u, expected %u. Steps:", seed, bad, res < BUFS ? "buffer" : "image", res < BUFS ? res : res - BUFS, word, map[BUFS + 1][res * WORDS + word], model[res][word]); for (int i = 0; i < nlog && i < 60; i++) printf(" %s%s", op_name[log[i]], i + 1 < nlog ? "," : ""); puts(""); if (++failed >= 3) break; }
  }
  printf("%d rounds, %d wrong\n%s\n", rounds, failed, failed ? "FAIL" : "OK"); _exit(failed != 0);
}
