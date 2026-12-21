// Draws a sky dome exactly on the far plane (z = w) over a cleared depth buffer, from random directions. Every pixel of the dome must pass the depth test.
// usage: fartest <driver .so | libvulkan.so> [pictures, 300] [first, 1]
// CROSS=1: the dome goes through the far plane in the middle of the picture instead. The half behind it must be gone, or stay with CLIP=0.
// CLAMP=0 turns depth clamping off, CLIP=0 clipping at the near and far plane. NEAR=<z>: the near end of the viewport's depth range, 0.01 as in a DirectX 11 game.
// FORMAT: 126 D32_SFLOAT, 130 D32_SFLOAT_S8_UINT (default), 129 D24_UNORM_S8_UINT, 124 D16_UNORM. DUMP=<file>: the first wrong picture.
// SHRINK=<f>: the dome lies at depth 1 - f of the far plane instead, to see how far off it must be to stay whole.
// REVERSE=1: the dome lies on the near plane instead, as with reversed depth, compared with greater or equal against a cleared 0.
// OP: the depth comparison, 3 less or equal (default), 2 equal, 1 less. CLEAR=<depth>: what the depth buffer holds before, 1 by default.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
enum { W = 1280, H = 720, RINGS = 10, PARTS = 24 };
static int current = -1;
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d (picture %d)\nFAIL\n", #x, r_, current); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
static const uint32_t vs[] =
#include "shaders/fartest_vs.inc"
;
static const uint32_t fs[] =
#include "shaders/fartest_fs.inc"
;
static uint32_t seed;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; }
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); int count = c > 2 ? atoi(a[2]) : 300, first = c > 3 ? atoi(a[3]) : 1, bad = 0; long long pixels = 0; float near_z = getenv("NEAR") ? atof(getenv("NEAR")) : 0.01f; int clamp = !getenv("CLAMP") || atoi(getenv("CLAMP")), clip = !getenv("CLIP") || atoi(getenv("CLIP"));
  void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p); VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gi(in, "vkGetPhysicalDeviceMemoryProperties"))(p, &mp);
  float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr}; VkPhysicalDeviceDepthClipEnableFeaturesEXT fc = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_ENABLE_FEATURES_EXT, .depthClipEnable = 1}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &fc, .dynamicRendering = 1}; VkPhysicalDeviceFeatures fe = {.depthClamp = 1}; const char *ext = "VK_EXT_depth_clip_enable";
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .pEnabledFeatures = &fe, .enabledExtensionCount = 1, .ppEnabledExtensionNames = &ext}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkGetDeviceQueue); F(vkCreateImage); F(vkGetImageMemoryRequirements); F(vkAllocateMemory); F(vkBindImageMemory); F(vkCreateImageView); F(vkCreateBuffer); F(vkGetBufferMemoryRequirements); F(vkBindBufferMemory); F(vkMapMemory); F(vkCreateShaderModule); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateCommandPool); F(vkResetCommandPool); F(vkAllocateCommandBuffers); F(vkBeginCommandBuffer); F(vkEndCommandBuffer);
  F(vkCmdPipelineBarrier); F(vkCmdBeginRendering); F(vkCmdEndRendering); F(vkCmdBindPipeline); F(vkCmdBindVertexBuffers); F(vkCmdPushConstants); F(vkCmdDraw); F(vkCmdCopyImageToBuffer); F(vkQueueSubmit); F(vkQueueWaitIdle);
  VkQueue q; vkGetDeviceQueue(d, 0, 0, &q); VkMemoryRequirements mr; VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; VkDeviceMemory m;
#define TYPE(bits, want) ({ uint32_t t_ = 0; while (t_ < mp.memoryTypeCount && (!((bits) >> t_ & 1) || (mp.memoryTypes[t_].propertyFlags & (want)) != (want))) t_++; if (t_ == mp.memoryTypeCount) { printf("no memory type with flags %#x\nFAIL\n", (unsigned)(want)); exit(1); } t_; })
  VkFormat fm[2] = {VK_FORMAT_R8G8B8A8_UNORM, getenv("FORMAT") ? atoi(getenv("FORMAT")) : VK_FORMAT_D32_SFLOAT_S8_UINT}; int stencil = fm[1] == VK_FORMAT_D32_SFLOAT_S8_UINT || fm[1] == VK_FORMAT_D24_UNORM_S8_UINT; VkImage im[2]; VkImageView iv[2];
  for (int i = 0; i < 2; i++) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fm[i], .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = i ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}; CHECK(vkCreateImage(d, &ci, 0, &im[i]));
    vkGetImageMemoryRequirements(d, im[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 1); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindImageMemory(d, im[i], m, 0)); VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fm[i], .subresourceRange = {i ? (stencil ? 6 : 2) : 1, 0, 1, 0, 1}}; CHECK(vkCreateImageView(d, &vi, 0, &iv[i]));
  }
  VkBuffer b[2]; uint8_t *px; float *v; for (int i = 0; i < 2; i++) { VkBufferCreateInfo bc = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = i ? RINGS * PARTS * 6 * 12 : W * H * 4, .usage = i ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT : VK_BUFFER_USAGE_TRANSFER_DST_BIT}; CHECK(vkCreateBuffer(d, &bc, 0, &b[i])); vkGetBufferMemoryRequirements(d, b[i], &mr); ma.allocationSize = mr.size; ma.memoryTypeIndex = TYPE(mr.memoryTypeBits, 6); CHECK(vkAllocateMemory(d, &ma, 0, &m)); CHECK(vkBindBufferMemory(d, b[i], m, 0)); CHECK(vkMapMemory(d, m, 0, VK_WHOLE_SIZE, 0, i ? (void **)&v : (void **)&px)); }
  // A whole sphere around the camera
  for (int r = 0; r < RINGS; r++) for (int s = 0; s < PARTS; s++) { static const int q6[6][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 0}, {0, 1}, {1, 1}}; for (int k = 0; k < 6; k++) { float t = (float)(M_PI * (r + q6[k][0]) / RINGS), u = (float)(2 * M_PI * ((s + q6[k][1]) % PARTS) / PARTS); *v++ = 500 * sinf(t) * cosf(u); *v++ = 500 * cosf(t); *v++ = 500 * sinf(t) * sinf(u); } }
  struct { float m[16], colour[4], extra[4]; } push; int cross = getenv("CROSS") != 0; VkPushConstantRange pc = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push}; VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &li, 0, &pl));
  VkPipelineShaderStageCreateInfo ss[2]; for (int i = 0; i < 2; i++) { VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = i ? sizeof fs : sizeof vs, .pCode = i ? fs : vs}; VkShaderModule sm; CHECK(vkCreateShaderModule(d, &si, 0, &sm)); ss[i] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT, .module = sm, .pName = "main"}; }
  VkVertexInputBindingDescription vb = {0, 12, 0}; VkVertexInputAttributeDescription va = {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}; VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1, .pVertexBindingDescriptions = &vb, .vertexAttributeDescriptionCount = 1, .pVertexAttributeDescriptions = &va}; VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkViewport vp = {0, H, W, -H, near_z, 1}; VkRect2D sr = {{0, 0}, {W, H}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sr};
  VkPipelineRasterizationDepthClipStateCreateInfoEXT dc = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_DEPTH_CLIP_STATE_CREATE_INFO_EXT, .depthClipEnable = clip}; VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, &dc, .depthClampEnable = clamp, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
  VkPipelineDepthStencilStateCreateInfo zs = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = 1, .depthCompareOp = getenv("OP") ? atoi(getenv("OP")) : getenv("REVERSE") ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL}; VkPipelineColorBlendAttachmentState at = {.colorWriteMask = 15, .blendEnable = 1, .srcColorBlendFactor = VK_BLEND_FACTOR_ONE, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE, .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at};
  VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = fm, .depthAttachmentFormat = fm[1], .stencilAttachmentFormat = stencil ? fm[1] : 0}; VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .stageCount = 2, .pStages = ss, .pVertexInputState = &vis, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &zs, .pColorBlendState = &bl, .layout = pl}; VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe));
  VkCommandPoolCreateInfo po = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(d, &po, 0, &cp)); VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(d, &ca, &cb));
  for (current = first; current < first + count; current++) {
    seed = current * 2654435761u | 1; float yaw = rnd() * 6.2831853f, pitch = rnd() * 2.4f - 1.2f, f = 1 / tanf(0.4f + rnd() * 0.5f), zn = 10, zf = 300000; float sy = sinf(yaw), cy = cosf(yaw), sp = sinf(pitch), cp_ = cosf(pitch);
    float X[3] = {cy, 0, -sy}, Z[3] = {sy * cp_, sp, cy * cp_}, Y[3] = {Z[1] * X[2] - Z[2] * X[1], Z[2] * X[0] - Z[0] * X[2], Z[0] * X[1] - Z[1] * X[0]}, off[3] = {rnd() * 40 - 20, rnd() * 40 - 20, rnd() * 40 - 20};
    for (int k = 0; k < 3; k++) { push.m[k * 4] = X[k] * f * H / W; push.m[k * 4 + 1] = Y[k] * f; push.m[k * 4 + 2] = Z[k] * zf / (zf - zn); push.m[k * 4 + 3] = Z[k]; }
    for (int k = 0; k < 4; k++) push.m[12 + k] = push.m[k] * off[0] + push.m[4 + k] * off[1] + push.m[8 + k] * off[2];
    push.extra[0] = cross ? (rnd() < 0.5f ? -1 : 1) * (0.001f + rnd() * 0.3f) : 0;
    push.extra[1] = getenv("REVERSE") ? 1 : getenv("SHRINK") ? atof(getenv("SHRINK")) : 0;
    push.colour[0] = push.colour[1] = push.colour[2] = push.colour[3] = 64 / 255.0f;
    CHECK(vkResetCommandPool(d, cp, 0)); VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi)); VkImageMemoryBarrier ib[2]; for (int i = 0; i < 2; i++) ib[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = im[i], .subresourceRange = {i ? (stencil ? 6 : 2) : 1, 0, 1, 0, 1}}; vkCmdPipelineBarrier(cb, 0x10000, 0x10000, 0, 0, 0, 0, 0, 2, ib);
    VkRenderingAttachmentInfo ra[2]; for (int i = 0; i < 2; i++) ra[i] = (VkRenderingAttachmentInfo){VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = iv[i], .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE}; ra[1].clearValue.depthStencil.depth = getenv("CLEAR") ? strtof(getenv("CLEAR"), 0) : getenv("REVERSE") ? 0 : 1;
    VkRenderingInfo rn = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {W, H}}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = ra, .pDepthAttachment = &ra[1], .pStencilAttachment = stencil ? &ra[1] : 0}; vkCmdBeginRendering(cb, &rn); vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); VkDeviceSize zero = 0; vkCmdBindVertexBuffers(cb, 0, 1, &b[1], &zero); vkCmdPushConstants(cb, pl, pc.stageFlags, 0, sizeof push, &push); vkCmdDraw(cb, RINGS * PARTS * 6, 1, 0, 0); vkCmdEndRendering(cb);
    ib[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; ib[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; ib[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL; vkCmdPipelineBarrier(cb, 0x10000, 0x10000, 0, 0, 0, 0, 0, 1, ib); VkBufferImageCopy co = {.imageSubresource = {1, 0, 0, 1}, .imageExtent = {W, H, 1}}; vkCmdCopyImageToBuffer(cb, im[0], VK_IMAGE_LAYOUT_GENERAL, b[0], 1, &co); VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT}; vkCmdPipelineBarrier(cb, 0x1000, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, 0, 0, 0); CHECK(vkEndCommandBuffer(cb));
    VkSubmitInfo su = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &su, 0)); CHECK(vkQueueWaitIdle(q));
    // Seen from inside, the sphere covers every pixel exactly once
    int miss = 0, x0 = W, x1 = 0, y0 = H, y1 = 0; for (int i = 0; i < W * H; i++) if (px[i * 4] != 64) { float at = (i % W + 0.5f) / W * 2 - 1; if (cross && clip && (fabsf(at) < 0.01f || at * push.extra[0] > 0)) continue; miss++; int x = i % W, y = i / W; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (cross && clip) for (int i = 0; i < W * H; i++) { float at = (i % W + 0.5f) / W * 2 - 1; if (px[i * 4] && fabsf(at) > 0.01f && at * push.extra[0] > 0) { miss++; y1 = i / W; x1 = i % W; } }
    if (miss) { if (bad < 6) printf("  picture %d: %d pixels wrong, x %d to %d, y %d to %d\n", current, miss, x0, x1, y0, y1); if (!bad && getenv("DUMP")) { FILE *o = fopen(getenv("DUMP"), "wb"); fwrite(px, 1, W * H * 4, o); fclose(o); } bad++; pixels += miss; }
  }
  printf("%d of %d pictures wrong, %lld pixels\n%s\n", bad, count, pixels, bad ? "FAIL" : "OK"); _exit(bad != 0);
}
