#version 450
// All shaders of synctest.c, selected with -D. Each one reads 4096 numbers from somewhere and writes number * 3 + add somewhere else.
layout(push_constant) uniform P { uint add; uint work; } p;
uint result(uint v) { uint x = v | 1u; for (uint i = 0u; i < p.work; i++) x = x * 1664525u + (x >> 7); return v * 3u + p.add + (x == 0u ? 1u : 0u); } // x is never 0
#ifdef COMPUTE
layout(local_size_x = 64) in;
layout(set = 0, binding = 0, std430) readonly buffer A { uint v[]; } a; layout(set = 0, binding = 1, std430) writeonly buffer B { uint v[]; } b;
void main() { b.v[gl_GlobalInvocationID.x] = result(a.v[gl_GlobalInvocationID.x]); }
#endif
#ifdef VS_FULL
void main() { gl_Position = vec4(vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0, 0, 1); }
#endif
#if defined VS_TEXTURE || defined VS_ATTRIBUTE
layout(location = 0) flat out uint o;
#ifdef VS_TEXTURE
layout(set = 0, binding = 2) uniform usampler2D t;
#else
layout(location = 0) in uint number; layout(location = 1) in uint first; // the first number of the buffer, for every vertex
#endif
void main() {
  ivec2 c = ivec2(gl_VertexIndex & 63, gl_VertexIndex >> 6); gl_Position = vec4((vec2(c) + 0.5) / 32.0 - 1.0, 0, 1); gl_PointSize = 1.0;
#ifdef VS_TEXTURE
  o = result(texelFetch(t, c, 0).x); // the column depends on the image too, because positions are calculated long before everything else
  c.x ^= int(texelFetch(t, ivec2(0), 0).x & 63u); gl_Position.x = (float(c.x) + 0.5) / 32.0 - 1.0;
#else
  o = result(number);
  c.x ^= int(first & 63u); gl_Position.x = (float(c.x) + 0.5) / 32.0 - 1.0;
#endif
}
#endif
#ifdef FS_FLAT
layout(location = 0) flat in uint i; layout(location = 0) out uint o;
void main() { o = i; }
#endif
#if defined FS_BUFFER || defined FS_TEXTURE || defined FS_STORE
layout(location = 0) out uint o;
layout(set = 0, binding = 0, std430) readonly buffer A { uint v[]; } a; layout(set = 0, binding = 1, std430) writeonly buffer B { uint v[]; } b; layout(set = 0, binding = 2) uniform usampler2D t;
void main() {
  ivec2 c = ivec2(gl_FragCoord.xy); uint n = c.x + c.y * 64;
#ifdef FS_TEXTURE
  o = result(texelFetch(t, c, 0).x);
#else
  o = result(a.v[n]);
#endif
#ifdef FS_STORE
  b.v[n] = o;
#endif
}
#endif
