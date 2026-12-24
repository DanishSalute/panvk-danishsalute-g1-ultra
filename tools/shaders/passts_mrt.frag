#version 450
// Six targets, 24 bytes per pixel. Every layer adds a value that depends on the pixel and the target,
// so that a tile in the wrong place shows. mrt_want() in passts.c is the same sum.
layout(constant_id = 0) const uint BLEND_LAST = 0;
layout(location = 0) flat in uint layer;
layout(location = 0) out vec4 c0;
layout(location = 1) out vec4 c1;
layout(location = 2) out vec4 c2;
layout(location = 3) out vec4 c3;
layout(location = 4) out vec2 c4;
layout(location = 5) out float c5;
void main() {
  uvec2 p = uvec2(gl_FragCoord.xy);
  uint h = p.x + p.y * 2u + (p.x >> 4) * 3u + (p.y >> 4);
  uvec4 s = uvec4(h, h + 1u, h + 2u, h + 3u);
  c0 = vec4((s & 3u) + 1u) / 255.0;
  c1 = vec4(((s + 1u) & 3u) + 1u) / 255.0;
  c2 = vec4(((s + 2u) & 3u) + 1u) / 255.0;
  c3 = vec4(((s + 3u) & 3u) + 1u) / 255.0;
  c4 = vec2((p >> 6) + 1u);
  // Without blending the last layer must win, so it writes the whole sum.
  c5 = float(((p.y >> 2) * 512u + (p.x >> 2) + 1u) * (BLEND_LAST != 0u ? 1u : layer + 1u));
}
