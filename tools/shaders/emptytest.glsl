#version 450
// Shaders of emptytest.c, selected with -D. Every pixel counts itself in a buffer, there is no picture to draw into.
layout(push_constant) uniform P { uint side; uint layer; } p;
#ifdef VS
void main() { gl_Position = vec4(vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0, 0, 1); }
#endif
#ifdef VS_LAYER
#extension GL_ARB_shader_viewport_layer_array : require
void main() { gl_Position = vec4(vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0, 0, 1); gl_Layer = int(p.layer); }
#endif
#ifdef FS
layout(set = 0, binding = 0, std430) buffer B { uint n[]; } b;
void main() { uvec2 c = uvec2(gl_FragCoord.xy); if (c.x < p.side && c.y < p.side) atomicAdd(b.n[c.y * p.side + c.x], 1u + uint(gl_Layer) * 1000u); }
#endif
