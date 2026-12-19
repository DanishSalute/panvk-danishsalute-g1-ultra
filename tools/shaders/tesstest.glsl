// One control point per patch, as in the game this test was written for. Every patch becomes a small square of LEVEL x LEVEL cells.
// Build each stage with glslc -O -mfmt=c -DVS, -DPLAIN, -DTCS, -DTES, -DFS. PLAIN draws the same squares without tessellation.
#version 450
layout(push_constant) uniform P { int cols, rows, level; float hidden; } k;
vec4 place(int id, vec2 uv) {
  ivec2 c = ivec2(id % k.cols, id / k.cols % k.rows);
  return vec4((vec2(c) + 0.1 + 0.8 * uv) / vec2(k.cols, k.rows) * 2.0 - 1.0, 0.5, 1.0);
}
#ifdef VS
layout(location = 0) flat out int id;
void main() { id = gl_VertexIndex; gl_Position = vec4(0, 0, 0, 1); }
#endif
#ifdef PLAIN
layout(location = 0) out vec3 col;
void main() {
  int n = k.level * k.level * 6, id = gl_VertexIndex / n, v = gl_VertexIndex % n, cell = v / 6, q = v % 6;
  vec2 uv = (vec2(cell % k.level, cell / k.level) + vec2(q == 1 || q == 2 || q == 4, q == 2 || q == 4 || q == 5)) / float(k.level);
  col = vec3(uv, 0.5); gl_Position = place(id, uv);
}
#endif
#ifdef TCS
layout(vertices = 1) out;
layout(location = 0) flat in int id[];
layout(location = 0) out int oid[];
void main() {
  oid[gl_InvocationID] = id[0];
  float l = k.hidden < 0.0 ? (id[0] % int(-k.hidden) == 0 ? 64.0 : float(k.level)) : fract(float(id[0]) * 0.618034) < k.hidden ? 0.0 : float(k.level);
  gl_TessLevelOuter[0] = gl_TessLevelOuter[1] = gl_TessLevelOuter[2] = gl_TessLevelOuter[3] = l; gl_TessLevelInner[0] = gl_TessLevelInner[1] = l;
}
#endif
#ifdef TES
layout(quads, equal_spacing, ccw) in;
layout(location = 0) in int oid[];
layout(location = 0) out vec3 col;
void main() { col = vec3(gl_TessCoord.xy, 0.5); gl_Position = place(oid[0], gl_TessCoord.xy); }
#endif
#ifdef FS
layout(location = 0) in vec3 col;
layout(location = 0) out vec4 o;
void main() { o = vec4(col, 1.0); }
#endif
