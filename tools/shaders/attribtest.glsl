// Shaders of attribtest.c. glslc -O -mfmt=c, NDK shader-tools:
// for n in 1 4 16 17 18 20 31 32: -fshader-stage=vertex -DVS -DN=n -o attribtest_vs$n.inc; -fshader-stage=geometry -DGS -o attribtest_gs.inc; -fshader-stage=fragment -DFS -o attribtest_fs.inc
#version 450
#ifdef VS
layout(location = 0) in uvec2 a[N];
layout(set = 0, binding = 0) uniform U { uint seed; } u;
layout(push_constant) uniform P { uint perInstance, first; } p;
layout(location = 0) flat out uvec2 o;
uint check(uvec2 got, int i) {
  uint want = 1 + i * 64 + ((p.perInstance >> i & 1) != 0 ? gl_InstanceIndex : gl_VertexIndex);
  return got == uvec2(want, want ^ u.seed) ? 0 : 1u << i;
}
void main() {
  uint wrong = 0;
#define T(i) if (N > i) wrong |= check(a[i < N ? i : 0], i)
  T(0); T(1); T(2); T(3); T(4); T(5); T(6); T(7); T(8); T(9); T(10); T(11); T(12); T(13); T(14); T(15);
  T(16); T(17); T(18); T(19); T(20); T(21); T(22); T(23); T(24); T(25); T(26); T(27); T(28); T(29); T(30); T(31);
  // The place comes from the index and the instance only. An index that is not ours lands outside the picture.
  uint c = gl_VertexIndex - p.first, cell = gl_InstanceIndex - p.first;
  gl_Position = c < 4 ? vec4(vec2(cell & 1, cell >> 1 & 1) + vec2(c & 1, c >> 1) - 1.0, 0, 1) : vec4(9, 9, 0, 1);
  o = uvec2(wrong, 0x5000 + gl_InstanceIndex);
}
#endif
#ifdef GS
layout(triangles) in; layout(triangle_strip, max_vertices = 3) out;
layout(location = 0) flat in uvec2 i[]; layout(location = 0) flat out uvec2 o;
void main() { for (int k = 0; k < 3; k++) { gl_Position = gl_in[k].gl_Position; o = i[0]; EmitVertex(); } }
#endif
#ifdef FS
layout(location = 0) flat in uvec2 i; layout(location = 0) out uvec2 o;
void main() { o = i; }
#endif
