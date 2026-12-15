// Measures what one draw call costs the processor, for different things a game changes between draws, and checks every draw.
// usage: recordtest <driver .so | libvulkan.so> [frames] [scene]     Prints nanoseconds per draw, the fastest and the average frame, and how
// long the GPU takes for the fastest frame.
// Compare a driver with the phone's own one, and bind it to one core: taskset 80 ./recordtest ...
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 64, CELL = 8, SIZE = SIDE * CELL, DRAWS = SIDE * SIDE, SETS = 64, STEP = 256 };
static const uint32_t vs[] =
#include "shaders/recordtest_vert.inc"
;
static const uint32_t fs[] =
#include "shaders/recordtest_frag.inc"
;
enum { SET = 1, DYNAMIC = 2, PUSH = 4, VERTEX = 8, PIPELINE = 16 };
static const struct { const char *name; int change; } scene[] = {{"nothing", 0}, {"descriptor set", SET}, {"dynamic offset", DYNAMIC}, {"push constant", PUSH},
  {"vertex buffer", VERTEX}, {"pipeline", PIPELINE}, {"everything", SET | DYNAMIC | PUSH | VERTEX | PIPELINE}};
static const char *current = "start";
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (%s)\nFAIL\n", #x, r_, current); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0);
  int frames = c > 2 ? atoi(a[2]) : 60, only = c > 3 ? atoi(a[3]) : -1; long wrong = 0;
  void *h = dlopen(a[1], RTLD_NOW);
  if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr");
  if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
  VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView);
  F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout);
  F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer);
  F(vkEndCommandBuffer); F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants);
  F(vkCmdDraw); F(vkCmdBindVertexBuffers); F(vkCmdCopyImageToBuffer); F(vkCmdBindDescriptorSets); F(vkQueueSubmit); F(vkQueueWaitIdle);
  F(vkCreateDescriptorSetLayout); F(vkCreateDescriptorPool); F(vkAllocateDescriptorSets); F(vkUpdateDescriptorSets);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m;

  VkImage im; VkImageView iv;
  VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {SIZE, SIZE, 1},
    .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
  CHECK(vkCreateImage(d, &ci, 0, &im)); vkGetImageMemoryRequirements(d, im, &mr);
  VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = TYPE(mr.memoryTypeBits, 1)};
  CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im, m, 0));
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .subresourceRange = {1, 0, 1, 0, 1}};
  CHECK(vkCreateImageView(d, &vi, 0, &iv));

  // Buffer 0: picture, 1: vertices, 2: constants
  struct vertex { float x, y, blue, a[4], b[4]; };
  const VkDeviceSize sizes[3] = {SIZE * SIZE * 4, sizeof(struct vertex) * DRAWS * 6, SETS * 2 * STEP}; VkBuffer b[3]; void *map[3];
  for (int i = 0; i < 3; i++) {
    VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = sizes[i], .usage = i == 0 ? VK_BUFFER_USAGE_TRANSFER_DST_BIT : i == 1 ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT : VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
    CHECK(vkCreateBuffer(d, &bc, 0, &b[i])); vkGetBufferMemoryRequirements(d, b[i], &mr);
    ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6);
    CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b[i], m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, &map[i]));
  }
  for (int i = 0; i < DRAWS * 6; i++) {
    int draw = i / 6, k = i % 6, x = draw % SIDE + (k == 1 || k == 4 || k == 5), y = draw / SIDE + (k == 2 || k == 3 || k == 5);
    ((struct vertex *)map[1])[i] = (struct vertex){x * 2.0f / SIDE - 1, y * 2.0f / SIDE - 1, (draw >> 4) / 255.0f};
  }
  for (int i = 0; i < SETS * 2; i++) *(float *)((char *)map[2] + i * STEP) = i < SETS ? i / 255.0f : (i - SETS) * 2 / 255.0f;

  // Set 0: a constant buffer for each set. Set 1: one constant buffer with a dynamic offset.
  VkDescriptorSetLayout sl[2]; VkDescriptorSet ds[SETS + 1];
  VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, SETS}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}};
  VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = SETS + 1, .poolSizeCount = 2, .pPoolSizes = ps}; VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(d, &pi, 0, &dp));
  for (int i = 0; i < 2; i++) {
    VkDescriptorSetLayoutBinding lb = {0, ps[i].type, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0};
    VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &lb}; CHECK(vkCreateDescriptorSetLayout(d, &lc, 0, &sl[i]));
  }
  for (int i = 0; i <= SETS; i++) {
    VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl[i == SETS]}; CHECK(vkAllocateDescriptorSets(d, &da, &ds[i]));
    VkDescriptorBufferInfo dbi = {b[2], i * STEP, 16}; VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds[i], .descriptorCount = 1, .descriptorType = ps[i == SETS].type, .pBufferInfo = &dbi}; vkUpdateDescriptorSets(d, 1, &w, 0, 0);
  }

  VkShaderModule sm[2];
  for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof fs : sizeof vs, .pCode = i ? fs : vs}; CHECK(vkCreateShaderModule(d, &si, 0, &sm[i])); }
  VkPushConstantRange pc = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 4};
  VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 2, .pSetLayouts = sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkVertexInputBindingDescription vb = {0, sizeof(struct vertex), VK_VERTEX_INPUT_RATE_VERTEX};
  VkVertexInputAttributeDescription va[4] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32_SFLOAT, 8}, {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 28}};
  VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1, .pVertexBindingDescriptions = &vb, .vertexAttributeDescriptionCount = 4, .pVertexAttributeDescriptions = va};
  VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkViewport vp = {0, 0, SIZE, SIZE, 0, 1}; VkRect2D sc = {{0, 0}, {SIZE, SIZE}};
  VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
  VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
  VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at};
  VkFormat fm = VK_FORMAT_R8G8B8A8_UNORM; VkPipelineRenderingCreateInfo pr2 = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &fm};
  VkPipeline pipe[2];
  for (int i = 0; i < 2; i++) {
    float id = i ? 1 : 0.2f; VkSpecializationMapEntry me = {0, 0, 4}; VkSpecializationInfo sp = {1, &me, 4, &id};
    VkPipelineShaderStageCreateInfo ss[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = sm[0], .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = sm[1], .pName = "main", .pSpecializationInfo = &sp}};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &pr2, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &bl, .layout = pl}; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[i]));
  }
  VkCommandPool cp; VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; CHECK(vkCreateCommandPool(d, &po, 0, &cp));
  VkCommandBuffer cb; VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));

  for (int s = 0; s < (int)(sizeof scene / sizeof *scene); s++) {
    if (only >= 0 && s != only) continue;
    current = scene[s].name; const int ch = scene[s].change; double best = 1e30, sum = 0, gpu = 1e30;
    for (int f = 0; f < frames; f++) {
      CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; CHECK(vkBeginCommandBuffer(cb, &bi));
      VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im, .subresourceRange = {1, 0, 1, 0, 1}}; vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkRenderingAttachmentInfo ra = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv, .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
      VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = sc, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ra}; vkCmdBeginRendering(cb, &ri);
      double t = now();
      for (int i = 0; i < DRAWS; i++) {
        if (!i || ch & PIPELINE) vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[i & 1]);
        if (!i || ch & SET) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &ds[i % SETS], 0, 0);
        if (!i || ch & DYNAMIC) { uint32_t o = i / 3 % SETS * STEP; vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 1, 1, &ds[SETS], 1, &o); }
        if (!i || ch & PUSH) { float v = (i * 7 & 255) / 255.0f; vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 4, &v); }
        if (!i || ch & VERTEX) { VkDeviceSize o = ch & VERTEX ? i * 6 * sizeof(struct vertex) : 0; vkCmdBindVertexBuffers(cb, 0, 1, &b[1], &o); }
        vkCmdDraw(cb, 6, 1, ch & VERTEX ? 0 : i * 6, 0);
      }
      t = now() - t; sum += t; if (t < best) best = t;
      vkCmdEndRendering(cb); ib.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; ib.oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &ib);
      VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {SIZE, SIZE, 1}}; vkCmdCopyImageToBuffer(cb, im, VK_IMAGE_LAYOUT_GENERAL, b[0], 1, &co);
      VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
      CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; double g = now(); CHECK(vkQueueSubmit(q, 1, &si, 0)); CHECK(vkQueueWaitIdle(q)); g = now() - g; if (g < gpu) gpu = g;
      if (f && f < frames - 1) continue;
      for (int i = 0; i < DRAWS; i++) {
        uint8_t *px = (uint8_t *)map[0] + ((i / SIDE * CELL + CELL / 2) * SIZE + i % SIDE * CELL + CELL / 2) * 4;
        int want[4] = {(ch & SET ? i % SETS : 0) + (ch & DYNAMIC ? i / 3 % SETS : 0), ch & PUSH ? i * 7 & 255 : 0, i >> 4, ch & PIPELINE && i & 1 ? 255 : 51};
        for (int k = 0; k < 4; k++) if (abs(px[k] - want[k]) > 1) { if (!wrong++) printf("%s: draw %d, colour %d is %d, expected %d\n", current, i, k, px[k], want[k]); break; }
      }
    }
    printf("%-15s fastest %5.0f ns per draw, average %5.0f ns, on the GPU %5.0f ns\n", current, best / DRAWS, sum / DRAWS / frames, gpu / DRAWS);
  }
  printf("%ld wrong draws\n%s\n", wrong, wrong ? "FAIL" : "OK"); return wrong != 0;
}
