// Compiles SPIR-V vertex, pixel or compute shaders with a driver and prints the compiler's statistics for each one.
// usage: shaderstat <driver .so> <file.vert|file.frag|file.comp> ...      One line per file. Finds shaders that use scratch memory or spill.
// Get the shaders of a game with MESA_SPIRV_DUMP_PATH=<folder> MESA_SHADER_CACHE_DISABLE=1.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#define CHECK(x) do { int r_ = (x); if (r_) { printf("%s = %d\n", #x, r_); _exit(1); } } while (0)
#define F(n) PFN_##n n = (PFN_##n)gd(d, #n)
// Pixel shaders are compiled as a pipeline library, because in a normal pipeline the driver removes inputs no vertex shader writes.
enum { MAX = 1 << 16 };
static uint32_t set_[MAX], bind_[MAX], loc_[MAX], op[MAX], a1[MAX], a2[MAX], a3[MAX], blk[MAX], cval[MAX]; static int hasb[MAX], hasl[MAX];
int main(int c, char **a) {
  setvbuf(stdout, 0, _IONBF, 0); void *h = dlopen(a[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
  PFN_vkGetInstanceProcAddr gi = (void *)dlsym(h, "vk_icdGetInstanceProcAddr"); if (!gi) gi = (void *)dlsym(h, "vkGetInstanceProcAddr");
  VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3}; VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai}; VkInstance in; CHECK(((PFN_vkCreateInstance)gi(0, "vkCreateInstance"))(&ic, 0, &in));
  uint32_t n = 1; VkPhysicalDevice p; ((PFN_vkEnumeratePhysicalDevices)gi(in, "vkEnumeratePhysicalDevices"))(in, &n, &p);
  VkPhysicalDeviceFeatures2 f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; ((PFN_vkGetPhysicalDeviceFeatures2)gi(in, "vkGetPhysicalDeviceFeatures2"))(p, &f2); f2.features.robustBufferAccess = 1;
  VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR pe = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR, &f2, 1}; VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT gl = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT, &pe, 1}; VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &gl, .shaderDemoteToHelperInvocation = 1, .dynamicRendering = 1};
  const char *ext[] = {"VK_KHR_pipeline_executable_properties", "VK_KHR_pipeline_library", "VK_EXT_graphics_pipeline_library"}; float pr = 1; VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi, .enabledExtensionCount = 3, .ppEnabledExtensionNames = ext}; VkDevice d; CHECK(((PFN_vkCreateDevice)gi(in, "vkCreateDevice"))(p, &di, 0, &d)); PFN_vkGetDeviceProcAddr gd = (void *)gi(in, "vkGetDeviceProcAddr");
  F(vkCreateShaderModule); F(vkCreateDescriptorSetLayout); F(vkCreatePipelineLayout); F(vkCreateGraphicsPipelines); F(vkCreateComputePipelines); F(vkDestroyPipeline); F(vkDestroyShaderModule); F(vkGetPipelineExecutablePropertiesKHR); F(vkGetPipelineExecutableStatisticsKHR);
  for (int i = 2; i < c; i++) {
    FILE *f = fopen(a[i], "rb"); if (!f) continue; fseek(f, 0, SEEK_END); long len = ftell(f); rewind(f); uint32_t *w = malloc(len); fread(w, 1, len, f); fclose(f); if (w[3] >= MAX) { free(w); continue; }
    memset(hasb, 0, sizeof hasb); memset(hasl, 0, sizeof hasl); memset(op, 0, sizeof op); memset(blk, 0, sizeof blk); memset(set_, 0, sizeof set_); char name[256] = "main"; int comp = 0, frag = 0, nv = 0; static uint32_t var[4096], vsc[4096];
    for (long x = 5; x < len / 4 && (w[x] & 0xffff) != 54; x += w[x] >> 16) { uint32_t o = w[x] & 0xffff, *q = w + x + 1;
      if (o == 15) { comp = q[0] == 5; frag = q[0] == 4; strncpy(name, (char *)(q + 2), 255); }
      if (o == 71) { if (q[1] == 34) set_[q[0]] = q[2]; if (q[1] == 33) { bind_[q[0]] = q[2]; hasb[q[0]] = 1; } if (q[1] == 30) { loc_[q[0]] = q[2]; hasl[q[0]] = 1; } if (q[1] == 3) blk[q[0]] = 1; }
      if (o >= 19 && o <= 33) { op[q[0]] = o; int k = w[x] >> 16; a1[q[0]] = k > 2 ? q[1] : 0; a2[q[0]] = k > 3 ? q[2] : 0; a3[q[0]] = o == 25 ? q[6] : 0; }
      if (o == 43) cval[q[1]] = q[2]; if (o == 59 && nv < 4096) { var[nv] = q[1]; vsc[nv++] = q[2]; a1[q[1]] = q[0]; } }
    static VkDescriptorSetLayoutBinding b[8][512]; int nb[8] = {0}, sets = 0, na = 0; VkVertexInputAttributeDescription at[32];
    for (int v = 0; v < nv; v++) { uint32_t id = var[v], t = a2[a1[id]]; /* OpTypePointer: storage class, type */
      if (vsc[v] == 1 && hasl[id] && na < 32) { uint32_t e = t; while (op[e] == 23 || op[e] == 24) e = a1[e]; at[na] = (VkVertexInputAttributeDescription){loc_[id], 0, op[e] == 22 ? VK_FORMAT_R32G32B32A32_SFLOAT : a2[e] ? VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_UINT, 0}; na++; }
      if (!hasb[id] || set_[id] > 7) continue; uint32_t cnt = 1; while (op[t] == 28 || op[t] == 29) { cnt = op[t] == 28 ? cval[a2[t]] : 64; t = a1[t]; }
      VkDescriptorType dt = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; if (vsc[v] == 12 || blk[t]) dt = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; if (op[t] == 26) dt = VK_DESCRIPTOR_TYPE_SAMPLER; if (op[t] == 27) dt = a2[a1[t]] == 5 ? VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      if (op[t] == 25) dt = a2[t] == 5 ? (a3[t] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) : a2[t] == 6 ? VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT : a3[t] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      int s = set_[id], dup = 0; for (int y = 0; y < nb[s]; y++) dup |= b[s][y].binding == bind_[id]; if (!dup && nb[s] < 512) b[s][nb[s]++] = (VkDescriptorSetLayoutBinding){bind_[id], dt, cnt, VK_SHADER_STAGE_ALL}; if (s + 1 > sets) sets = s + 1; }
    VkDescriptorSetLayout sl[8]; for (int s = 0; s < sets; s++) { VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = nb[s], .pBindings = b[s]}; CHECK(vkCreateDescriptorSetLayout(d, &li, 0, &sl[s])); }
    VkPushConstantRange pc = {VK_SHADER_STAGE_ALL, 0, 128}; VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = sets, .pSetLayouts = sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc}; VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(d, &pi, 0, &pl));
    VkShaderModuleCreateInfo si = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = len, .pCode = w}; VkShaderModule m; CHECK(vkCreateShaderModule(d, &si, 0, &m));
    VkPipelineShaderStageCreateInfo ss = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = comp ? VK_SHADER_STAGE_COMPUTE_BIT : frag ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT, .module = m, .pName = name}; VkPipeline pipe; int r;
    if (comp) { VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .flags = VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR, .stage = ss, .layout = pl}; r = vkCreateComputePipelines(d, 0, 1, &ci, 0, &pipe); }
    else {
      VkVertexInputBindingDescription vb = {0, 16}; VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1, .pVertexBindingDescriptions = &vb, .vertexAttributeDescriptionCount = na, .pVertexAttributeDescriptions = at};
      VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST}; VkViewport vp = {0, 0, 64, 64, 0, 1}; VkRect2D sc = {{0, 0}, {64, 64}}; VkPipelineViewportStateCreateInfo vt = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
      VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1}; VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1}; VkPipelineDepthStencilStateCreateInfo dz = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; VkPipelineColorBlendStateCreateInfo bl = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
      VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT}; VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, .flags = VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR, .stageCount = 1, .pStages = &ss, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vt, .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &dz, .pColorBlendState = &bl, .layout = pl}; VkGraphicsPipelineLibraryCreateInfoEXT lib = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, &ri, VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT}; if (frag) { gp.pNext = &lib; gp.flags |= VK_PIPELINE_CREATE_LIBRARY_BIT_KHR; } r = vkCreateGraphicsPipelines(d, 0, 1, &gp, 0, &pipe); }
    char *base = strrchr(a[i], '/'); printf("%.14s", base ? base + 1 : a[i]); if (r) { printf(" create=%d\n", r); free(w); continue; }
    VkPipelineInfoKHR pinf = {VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, .pipeline = pipe}; uint32_t ne = 0; vkGetPipelineExecutablePropertiesKHR(d, &pinf, &ne, 0); VkPipelineExecutablePropertiesKHR ep[8]; for (int y = 0; y < 8; y++) ep[y] = (VkPipelineExecutablePropertiesKHR){VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR}; if (ne > 8) ne = 8; vkGetPipelineExecutablePropertiesKHR(d, &pinf, &ne, ep);
    for (uint32_t e = 0; e < ne; e++) { VkPipelineExecutableInfoKHR ei = {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR, .pipeline = pipe, .executableIndex = e}; uint32_t ns = 0; vkGetPipelineExecutableStatisticsKHR(d, &ei, &ns, 0); VkPipelineExecutableStatisticKHR *st = calloc(ns, sizeof *st); for (uint32_t y = 0; y < ns; y++) st[y].sType = VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR; vkGetPipelineExecutableStatisticsKHR(d, &ei, &ns, st);
      printf(" | %s", ep[e].name); for (uint32_t y = 0; y < ns; y++) if (st[y].format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_FLOAT64_KHR) printf(";%s=%.2f", st[y].name, st[y].value.f64); else printf(";%s=%llu", st[y].name, (unsigned long long)st[y].value.u64); free(st); }
    printf("\n"); vkDestroyPipeline(d, pipe, 0); vkDestroyShaderModule(d, m, 0); free(w);
  }
  _exit(0);
}
