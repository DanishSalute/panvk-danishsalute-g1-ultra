// Draws full screen triangles on top of each other, cut by random clip and cull distances, and compares every pixel with what the processor calculates.
// usage: cliptest <driver .so> [pictures] [first]      The same pixel shader is used with vertex shaders that do and do not write distances,
// in whole pipelines, in pipelines put together from libraries, and in libraries linked with optimization.
// TIME=<layers> instead draws that many full screen layers without any distances, the nearest one last, and prints the time for each kind of pipeline.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { SIDE = 64, SHAPES = 6, MODES = 3, DRAWS = 24 };
static int current = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (picture %d)\nFAIL\n", #x, r_, current); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
#define CODE(name) static const uint32_t name[] =
CODE(vs)
#include "shaders/cliptest_vs.inc"
;
CODE(vs_clip)
#include "shaders/cliptest_vs_clip.inc"
;
CODE(vs_both)
#include "shaders/cliptest_vs_both.inc"
;
CODE(vs_cull)
#include "shaders/cliptest_vs_cull.inc"
;
CODE(gs)
#include "shaders/cliptest_gs.inc"
;
CODE(gs_clip)
#include "shaders/cliptest_gs_clip.inc"
;
CODE(fs)
#include "shaders/cliptest_fs.inc"
;
static const struct { const char *name; const uint32_t *v; size_t vn; const uint32_t *g; size_t gn; int clip, cull; } shape[SHAPES] = {{"nothing", vs, sizeof vs}, {"2 clip", vs_clip, sizeof vs_clip, 0, 0, 2, 0}, {"clip and cull", vs_both, sizeof vs_both, 0, 0, 1, 1},
  {"cull", vs_cull, sizeof vs_cull, 0, 0, 0, 1}, {"geometry shader", vs, sizeof vs, gs, sizeof gs}, {"geometry shader, 2 clip", vs, sizeof vs, gs_clip, sizeof gs_clip, 2, 0}};
static const char *mode_name[MODES] = {"whole", "libraries", "linked libraries"};
static uint32_t seed; static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) % n; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int count = c > 2 ? atoi(a[2]) : 100, first = c > 3 ? atoi(a[3]) : 1, layers = getenv("TIME") ? atoi(getenv("TIME")) : 0, side = layers ? 2048 : SIDE;
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
  VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  VkPhysicalDeviceFeatures have; ((PFN_vkGetPhysicalDeviceFeatures)gi(in, "vkGetPhysicalDeviceFeatures"))(p, &have); if (!have.shaderClipDistance || !have.shaderCullDistance || !have.geometryShader) { puts("this driver has no clip distances\nOK"); return 0; }
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; const char *ext[] = {"VK_KHR_pipeline_library", "VK_EXT_graphics_pipeline_library"};
  VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT lf = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT, .graphicsPipelineLibrary = 1};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &lf, .dynamicRendering = 1}; VkPhysicalDeviceFeatures fe = {.shaderClipDistance = 1, .shaderCullDistance = 1, .geometryShader = 1, .depthBounds = have.depthBounds};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 2, .ppEnabledExtensionNames = ext, .pEnabledFeatures = &fe}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d));
  PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory);
  F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer); F(vkCmdPipelineBarrier);
  F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle); F(vkCmdSetDepthBoundsTestEnable); F(vkCmdSetDepthBounds);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkDeviceMemory m; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkFormat fm[2] = {VK_FORMAT_R32_UINT, VK_FORMAT_D32_SFLOAT}; VkImage im[2]; VkImageView iv[2];
  for (int i = 0; i < 2; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {side, side, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = i ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    CHECK(vkCreateImage(d, &ci, 0, &im[i])); vkGetImageMemoryRequirements(d, im[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {1 + i, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  VkBuffer b; uint32_t *px; VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = side * side * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b)); vkGetBufferMemoryRequirements(d, b, &mr);
  ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b, m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, (void **)&px));
  struct { float plane[3][4], z; uint32_t id; } push = {0}; VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_GEOMETRY_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push};
  VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));

  // Pipelines. The libraries share one part with the pixel shader, which therefore cannot know who writes distances.
  static VkPipeline pipe[MODES][SHAPES]; double compile[MODES] = {0};
#define MODULE(code, size) ({ VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code}; VkShaderModule s_; CHECK(vkCreateShaderModule(d, &si, 0, &s_)); s_; })
  VkShaderModule fragment = MODULE(fs, sizeof fs);
  for (int mode = 0; mode < MODES; mode++) {
    VkPipeline shared[3] = {0};
    for (int s = 0; s < SHAPES; s++) {
      VkPipelineShaderStageCreateInfo ss[3] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fragment, .pName = "main"}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = MODULE(shape[s].v, shape[s].vn), .pName = "main"}};
      if (shape[s].g) ss[2] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_GEOMETRY_BIT, .module = MODULE(shape[s].g, shape[s].gn), .pName = "main"}; int before = 1 + (shape[s].g != 0);
      VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
      VkViewport vp = {0, 0, side, side, 0, 1}; VkRect2D sr = {{0, 0}, {side, side}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
      VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
      VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthWriteEnable = 1, .depthCompareOp = VK_COMPARE_OP_LESS};
      VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at};
      VkDynamicState dy[2] = {VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_BOUNDS}; VkPipelineDynamicStateCreateInfo dn = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = have.depthBounds ? 2 : 0, .pDynamicStates = dy};
      VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = fm, .depthAttachmentFormat = fm[1]};
      VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 1 + before, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .pDynamicState = &dn, .layout = pl};
      if (!mode) { double t0 = now(); CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe[mode][s])); compile[mode] += now() - t0; continue; }
      VkPipeline part[4]; static const VkGraphicsPipelineLibraryFlagsEXT what[4] = {VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT, VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT, VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT, VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT};
      for (int k = 0; k < 4; k++) {
        if (k < 3 && shared[k]) { part[k] = shared[k]; continue; }
        VkGraphicsPipelineLibraryCreateInfoEXT lc = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, &ri, .flags = what[k]}; VkGraphicsPipelineCreateInfo one = gp; one.pNext = &lc; one.flags = VK_PIPELINE_CREATE_LIBRARY_BIT_KHR | (mode == 2 ? VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT : 0);
        one.stageCount = k == 1 ? 1 : k == 3 ? before : 0; one.pStages = k == 3 ? ss + 1 : ss; double t0 = now(); CHECK(vkCreateGraphicsPipelines(d, 0, 1, &one, 0, &part[k])); compile[mode] += now() - t0; if (k < 3) shared[k] = part[k];
      }
      VkPipelineLibraryCreateInfoKHR all = {VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR, .libraryCount = 4, .pLibraries = part}; VkGraphicsPipelineCreateInfo whole = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &all, .flags = mode == 2 ? VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT : 0, .layout = pl};
      double t0 = now(); CHECK(vkCreateGraphicsPipelines(d, 0, 1, &whole, 0, &pipe[mode][s])); compile[mode] += now() - t0;
    }
  }

  int wrong = 0, skipped = 0, rounds = layers ? MODES * 8 : count; double best[MODES] = {1e9, 1e9, 1e9};
  for (int round = 0; round < rounds; round++) {
    current = first + round; seed = current * 2654435761u | 1; static uint32_t want[SIDE * SIDE]; static float depth[SIDE * SIDE]; static uint8_t sure[SIDE * SIDE]; char log[8192]; int used = 0; memset(want, 0, sizeof want); memset(sure, 1, sizeof sure); for (int i = 0; i < SIDE * SIDE; i++) depth[i] = 1;
    CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi)); VkImageMemoryBarrier ib[2]; VkRenderingAttachmentInfo ra[2];
    for (int i = 0; i < 2; i++) { ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[i], .subresourceRange = {1 + i, 0, 1, 0, 1}};
      ra[i] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[i], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; } ra[1].clearValue.depthStencil.depth = 1;
    vkCmdPipelineBarrier(cb, 1, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 2, ib); VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {side, side}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = ra, .pDepthAttachment = &ra[1]}; vkCmdBeginRendering(cb, &rn);
    for (int i = 0; i < (layers ? layers : DRAWS); i++) {
      int mode = layers ? round % MODES : rnd(MODES), s = layers ? 0 : rnd(SHAPES), bounds = !layers && have.depthBounds && rnd(4) == 0; push.id = i + 1; push.z = layers ? 1 - (i + 1.0f) / (layers + 1) : (rnd(999) + 1) / 1000.0f; float low = 0.3f, high = 0.9f;
      for (int k = 0; k < 3; k++) { push.plane[k][0] = rnd(2001) / 1000.0f - 1; push.plane[k][1] = rnd(2001) / 1000.0f - 1; push.plane[k][2] = 0; push.plane[k][3] = rnd(1601) / 1000.0f - 0.6f; }
      vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[mode][s]); if (have.depthBounds) { vkCmdSetDepthBoundsTestEnable(cb, bounds); vkCmdSetDepthBounds(cb, low, high); }
      vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); vkCmdDraw(cb, 3, 1, 0, 0); if (layers) continue;
      if (used < 8000) used += sprintf(log + used, " %d: %s, %s%s;", i + 1, shape[s].name, mode_name[mode], bounds ? ", depth bounds" : "");
      int gone = 0; for (int k = 0; k < shape[s].cull; k++) { float *f = push.plane[shape[s].clip + k]; gone |= f[3] - f[0] - f[1] < 0 && f[3] + 3 * f[0] - f[1] < 0 && f[3] - f[0] + 3 * f[1] < 0; } if (gone) continue;
      for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
        float u = (x + 0.5f) / 32 - 1, v = (y + 0.5f) / 32 - 1, near = 1; int w = y * SIDE + x, cut = 0; for (int k = 0; k < shape[s].clip; k++) { float *f = push.plane[k], e = f[0] * u + f[1] * v + f[3]; cut |= e < 0; if (fabsf(e) < near) near = fabsf(e); }
        if (near < 0.001f) sure[w] = 0; if (cut || !(push.z < depth[w]) || (bounds && (depth[w] < low || depth[w] > high))) continue; depth[w] = push.z; want[w] = push.id;
      }
    }
    vkCmdEndRendering(cb); ib[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; ib[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, ib);
    VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {side, side, 1}}; if (!layers) vkCmdCopyImageToBuffer(cb, im[0], VK_IMAGE_LAYOUT_GENERAL, b, 1, &co);
    VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, 0, 0, 0);
    CHECK(vkEndCommandBuffer(cb)); VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; double t0 = now(); CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q)); double t = now() - t0; if (layers) { if (t < best[round % MODES]) best[round % MODES] = t; continue; }
    int bad = 0, at = 0; for (int w = 0; w < SIDE * SIDE; w++) { if (!sure[w]) skipped++; else if (px[w] != want[w] && !bad++) at = w; }
    if (bad) { printf("picture %d: %d wrong pixels, first at %d %d: %u, expected %u. Draws:%s\n", current, bad, at % SIDE, at / SIDE, px[at], want[at], log); if (++wrong == 3) break; }
  }
  for (int i = 0; i < MODES; i++) { printf("%-17s %d pipelines in %.1f ms", mode_name[i], SHAPES, compile[i]); if (layers) printf(", %d layers in %.2f ms", layers, best[i]); puts(""); }
  if (!layers) printf("%d pictures, %d wrong, %.2f%% of the pixels too close to an edge to tell\n", count, wrong, skipped * 100.0 / SIDE / SIDE / count); puts(wrong ? "FAIL" : "OK"); _exit(wrong != 0);
}
