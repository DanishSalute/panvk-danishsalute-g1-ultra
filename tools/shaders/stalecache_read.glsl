#version 450
// Reads one texel per pixel and gives back its 32 bits. FMT: 0 R32_UINT, 1 RGBA8.
// HOW: 0 texelFetch, 1 nearest sampler, 2 uniform texel buffer. PIXEL: pixel shader, otherwise compute (for CONTROL=1).
layout(push_constant) uniform P { uint seq; uint size; uint first; };
#if FMT == 0
#define SAMPLER usampler2D
#define BUFFER usamplerBuffer
#define BITS(v) ((v).r)
#else
#define SAMPLER sampler2D
#define BUFFER samplerBuffer
#define BITS(v) packUnorm4x8(v)
#endif
#if HOW == 2
layout(set = 0, binding = 2) uniform BUFFER tex;
#else
layout(set = 0, binding = 0) uniform SAMPLER tex;
#endif
#ifdef PIXEL
layout(location = 0) out uint o;
#define AT uvec2(gl_FragCoord.xy)
#else
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 4, std430) writeonly buffer R { uint result[]; };
#define AT gl_GlobalInvocationID.xy
#endif
void main() {
  uvec2 at = AT;
#if HOW == 0
  uint w = BITS(texelFetch(tex, ivec2(at), 0));
#elif HOW == 1
  uint w = BITS(textureLod(tex, (vec2(at) + 0.5) / float(size), 0.0));
#else
  uint w = BITS(texelFetch(tex, int(at.y * size + at.x)));
#endif
#ifdef PIXEL
  o = w;
#else
  result[first + at.y * size + at.x] = w;
#endif
}
