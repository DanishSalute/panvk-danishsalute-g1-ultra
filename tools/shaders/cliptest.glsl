#version 450
// All shaders of cliptest.c, selected with -D. CLIP and CULL are the number of distances the last stage before the pixels writes.
layout(push_constant) uniform P { vec4 plane[3]; float z; uint id; } p;
#ifndef CLIP
#define CLIP 0
#endif
#ifndef CULL
#define CULL 0
#endif
#if CLIP > 0
#define CLIPS(v) for (int i = 0; i < CLIP; i++) gl_ClipDistance[i] = dot(p.plane[i], v);
#else
#define CLIPS(v)
#endif
#if CULL > 0
#define CULLS(v) for (int i = 0; i < CULL; i++) gl_CullDistance[i] = dot(p.plane[CLIP + i], v);
#else
#define CULLS(v)
#endif
#define DISTANCES(v) CLIPS(v) CULLS(v)
#if defined VS || defined GS
out gl_PerVertex { vec4 gl_Position;
#if CLIP > 0
  float gl_ClipDistance[CLIP];
#endif
#if CULL > 0
  float gl_CullDistance[CULL];
#endif
};
#endif
#ifdef VS
layout(location = 0) out vec2 place;
void main() { vec2 c = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0; place = c; gl_Position = vec4(c, p.z, 1); DISTANCES(vec4(c, 0, 1)) }
#endif
#ifdef GS
layout(triangles) in; layout(triangle_strip, max_vertices = 3) out; layout(location = 0) in vec2 from[]; layout(location = 0) out vec2 place;
void main() { for (int k = 0; k < 3; k++) { place = from[k]; gl_Position = gl_in[k].gl_Position; DISTANCES(vec4(gl_Position.xy, 0, 1)) EmitVertex(); } }
#endif
#ifdef FS
layout(location = 0) in vec2 place; layout(location = 0) out uint o;
void main() { o = p.id; if (any(greaterThan(abs(place - (gl_FragCoord.xy / 32.0 - 1.0)), vec2(0.01)))) o += 1000000u; } // the other varyings must still be right
#endif
