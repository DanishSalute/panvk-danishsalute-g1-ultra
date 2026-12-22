#version 450
// Writes the value of round "seq" for every texel, see word() in stalecache.c.
// TO: 0 R32_UINT image, 1 RGBA8 image, 2 storage buffer. PIXEL: pixel shader, otherwise compute.
layout(push_constant) uniform P { uint seq; uint size; uint first; };
#ifdef PIXEL
#define AT uvec2(gl_FragCoord.xy)
#if TO == 0
layout(location = 0) out uint o;
#elif TO == 1
layout(location = 0) out vec4 o;
#endif
#else
layout(local_size_x = 8, local_size_y = 8) in;
#define AT gl_GlobalInvocationID.xy
#if TO == 0
layout(set = 0, binding = 1, r32ui) uniform writeonly uimage2D img;
#elif TO == 1
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D img;
#endif
#endif
#if TO == 2
layout(set = 0, binding = 3, std430) writeonly buffer B { uint words[]; };
#endif
void main() {
  uvec2 at = AT;
  uint w = at.x * 73856093u ^ at.y * 19349663u ^ seq * 83492791u;
#if TO == 2
  words[at.y * size + at.x] = w;
#elif defined(PIXEL)
#if TO == 0
  o = w;
#else
  o = unpackUnorm4x8(w);
#endif
#else
#if TO == 0
  imageStore(img, ivec2(at), uvec4(w));
#else
  imageStore(img, ivec2(at), unpackUnorm4x8(w));
#endif
#endif
}
