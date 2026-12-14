#version 450
// Shaders of aheadtest.c, selected with -D. Every corner carries eight values that the pixel shader checks against what they must be there.
layout(push_constant) uniform P { uint columns; uint seed; uint work; } p;
float value(uint corner, uint i) { uint x = (corner + 1u) * 2654435761u ^ (i + p.seed) * 40503u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return float(x & 1023u); }
#ifdef VS
layout(location = 0) out vec4 a; layout(location = 1) out vec4 b; layout(location = 2) out vec4 e; layout(location = 3) out vec4 f; layout(location = 4) flat out uint corner;
void main() {
  uint quad = gl_VertexIndex / 6, k = gl_VertexIndex % 6, x = quad % p.columns, y = quad / p.columns; const uvec2 at[6] = {uvec2(0, 0), uvec2(1, 0), uvec2(0, 1), uvec2(1, 0), uvec2(1, 1), uvec2(0, 1)};
  gl_Position = vec4(vec2(uvec2(x, y) + at[k]) / float(p.columns) * 2.0 - 1.0, 0, 1); corner = gl_VertexIndex;
  // the same value on all three corners of a triangle, so it must arrive without any change
  uint t = gl_VertexIndex / 3; corner = t; a = vec4(value(t, 0), value(t, 1), value(t, 2), value(t, 3)); b = vec4(value(t, 4), value(t, 5), value(t, 6), value(t, 7)); e = a * 2.0; f = b + 7.0;
}
#endif
#ifdef FS
layout(location = 0) in vec4 a; layout(location = 1) in vec4 b; layout(location = 2) in vec4 e; layout(location = 3) in vec4 f; layout(location = 4) flat in uint corner; layout(location = 0) out uint o;
void main() {
  uint x = 1u; for (uint i = 0u; i < p.work; i++) x = x * 1664525u + (x >> 7) + 1u;
  uvec2 c = uvec2(gl_FragCoord.xy * float(p.columns) / 512.0); uint want = (c.x + c.y * p.columns) * 2u; // either triangle of the square this pixel is in
  bool right = corner / 2u == want / 2u; for (uint i = 0u; i < 4u; i++) right = right && abs(a[i] - value(corner, i)) < 0.5 && abs(b[i] - value(corner, i + 4u)) < 0.5 && abs(e[i] - 2.0 * value(corner, i)) < 0.5 && abs(f[i] - value(corner, i + 4u) - 7.0) < 0.5;
  o = right ? 1u : 2u + corner; if (x == 0u) o = 0u;
}
#endif
