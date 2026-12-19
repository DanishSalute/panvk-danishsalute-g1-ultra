// Random tessellated draws for tessrandom.c. Build each stage with glslc -O -mfmt=c -DVS, -DTCS_TRI, -DTCS_QUAD, -DTES_TRI, -DTES_QUAD, -DTES_LINE,
// -DGS, -DFS and -DCS. The corner data comes from a storage buffer, so a wrong vertex, instance or patch number changes the picture.
layout(push_constant) uniform P { vec4 rect; vec4 col; int level, mode; } k;
layout(set = 0, binding = 0) buffer B { vec4 data[]; } b;
#ifdef VS
layout(location = 0) in uint attr;
layout(location = 0) out vec4 p; layout(location = 1) flat out uint n;
void main() { vec4 d = b.data[(attr + gl_InstanceIndex * 7) % 1024u]; n = attr + gl_InstanceIndex * 131; p = d;
  gl_Position = vec4(k.rect.xy + k.rect.zw * d.xy, d.z, 1); }
#endif
#if defined(TCS_TRI) || defined(TCS_QUAD)
#ifdef TCS_TRI
layout(vertices = 3) out;
#else
layout(vertices = 4) out;
#endif
layout(location = 0) in vec4 p[]; layout(location = 1) flat in uint n[];
layout(location = 0) out vec4 q[]; layout(location = 1) patch out vec4 c;
void main() {
  int i = gl_InvocationID; q[gl_InvocationID] = p[i % gl_PatchVerticesIn]; gl_out[gl_InvocationID].gl_Position = gl_in[i % gl_PatchVerticesIn].gl_Position;
  if (i == 0) {
    float l = k.mode == 1 ? float(int(n[0]) % (k.level + 1)) : k.mode == 2 && gl_PrimitiveID % 3 == 0 ? 0.0 : float(k.level) + (k.mode == 3 ? 0.37 : 0.0);
    gl_TessLevelOuter[0] = l; gl_TessLevelOuter[1] = l; gl_TessLevelOuter[2] = max(l, 1.0) * sign(l); gl_TessLevelOuter[3] = l; gl_TessLevelInner[0] = l; gl_TessLevelInner[1] = l;
    c = fract(vec4(gl_PrimitiveID * 0.37, float(n[0]) * 0.11, 0.5, 1)); } }
#endif
#if defined(TES_TRI) || defined(TES_QUAD) || defined(TES_LINE)
#ifdef TES_TRI
layout(triangles, fractional_odd_spacing, cw) in;
#elif defined(TES_QUAD)
layout(quads, equal_spacing, ccw) in;
#else
layout(isolines, equal_spacing) in;
#endif
layout(location = 0) in vec4 q[]; layout(location = 1) patch in vec4 c; layout(location = 0) out vec4 o;
void main() { vec3 t = gl_TessCoord;
#ifdef TES_TRI
  gl_Position = gl_in[0].gl_Position * t.x + gl_in[1].gl_Position * t.y + gl_in[2].gl_Position * t.z;
#else
  gl_Position = mix(mix(gl_in[0].gl_Position, gl_in[1].gl_Position, t.x), mix(gl_in[2].gl_Position, gl_in[3].gl_Position, t.x), t.y);
#endif
  o = c * 0.5 + vec4(t, 1) * 0.25 + q[0] * 0.25 + float(gl_PrimitiveID % 5) * 0.03; }
#endif
#ifdef GS
layout(triangles) in; layout(triangle_strip, max_vertices = 3) out;
layout(location = 0) in vec4 p[]; layout(location = 0) out vec4 o;
void main() { for (int i = 0; i < 3; i++) { gl_Position = gl_in[i].gl_Position; o = p[i]; EmitVertex(); } }
#endif
#ifdef FS
layout(location = 0) in vec4 o; layout(location = 0) out vec4 f;
void main() { f = vec4(fract(o.rgb + k.col.rgb), 0.4); }
#endif
#ifdef PVS
layout(location = 0) in uint attr; layout(location = 0) out vec4 o;
void main() { vec4 d = b.data[attr % 1024u]; o = d; gl_Position = vec4(k.rect.xy + k.rect.zw * d.xy, d.z, 1); }
#endif
#ifdef CS
layout(local_size_x = 64) in;
void main() { uint i = gl_GlobalInvocationID.x; vec4 d = b.data[i]; b.data[i] = vec4(fract(d.x * 1.37 + 0.11), d.x, d.z, d.w); }
#endif
