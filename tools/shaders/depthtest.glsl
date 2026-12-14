#version 450
#extension GL_EXT_demote_to_helper_invocation : require
// All shaders of depthtest.c, selected with -D. The corners and the colour come with every draw.
layout(push_constant) uniform P { vec4 corner[3]; vec4 colour; uint id; uint work; } p;
#ifdef VS
layout(location = 0) out vec2 uv;
void main() { uv = vec2(gl_VertexIndex == 1, gl_VertexIndex == 2) * 8.0; gl_Position = p.corner[gl_VertexIndex]; }
#else
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 c0;
layout(location = 1) out vec4 c1;
#ifdef EARLY
layout(early_fragment_tests) in;
#endif
void main() {
  uint x = p.id | 1u; for (uint i = 0u; i < p.work; i++) x = x * 1664525u + (x >> 7); // x is never 0
  uvec2 q = uvec2(gl_FragCoord.xy);
#ifdef PATTERN
  if (((q.x / 3u + q.y / 5u + p.id) & 3u) == 0u) discard;
#endif
#ifdef HOLES
  if (fract(uv.x + uv.y) < 0.3) discard; // needs a value from the vertex shader before it knows whether the pixel counts
#endif
#ifdef SLOPE
  // The neighbours of a drawn pixel must keep working after they are discarded themselves, or the slope is wrong.
  if (fract(uv.x * 3.0 + uv.y) < 0.4) demote;
  vec2 d = vec2(dFdxFine(uv.x * uv.y), dFdyFine(uv.x * uv.x)); c0 = p.colour * (x == 0u ? 0.0 : 1.0); c1 = clamp(vec4(abs(d) * 4.0, p.colour.rg), 0.0, 1.0); return;
#endif
#ifdef ALPHA
  if (fract(uv.x * 2.0 + uv.y) < 0.2) discard;
  c0 = vec4(p.colour.rgb * (x == 0u ? 0.0 : 1.0), fract(uv.y * 0.7 + uv.x)); c1 = vec4(p.colour.bgr, float(p.id & 255u) / 255.0); return; // drawn with alpha-to-coverage
#endif
#ifdef DEPTH
  gl_FragDepth = float((q.x * 7u + q.y * 13u + p.id * 31u) & 255u) / 255.0;
#endif
#ifdef MASK
  gl_SampleMask[0] = int((q.x + q.y + p.id) & 1u) * 15;
#endif
  c0 = p.colour * (x == 0u ? 0.0 : 1.0); c1 = vec4(p.colour.bgr, float(p.id & 255u) / 255.0);
}
#endif
