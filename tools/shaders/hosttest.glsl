#version 450
// Shaders of hosttest.c, selected with -D. Every draw adds five small numbers, each from another place that the processor wrote.
layout(set = 0, binding = 0) uniform U { vec4 value; } u;
layout(set = 0, binding = 1) readonly buffer S { vec4 value[]; } s;
layout(set = 0, binding = 2) uniform sampler2D t;
layout(push_constant) uniform P { float value; uint index; uint work; } p;
#ifdef VS
layout(location = 0) in vec2 position;
layout(location = 1) in float number;
layout(location = 0) out vec3 v;
void main() { v = vec3(number, u.value.y, s.value[p.index].y); gl_Position = vec4(position, 0.5, 1.0); }
#else
layout(location = 0) in vec3 v;
layout(location = 0) out vec4 c;
void main() {
  uint x = p.index | 1u; for (uint i = 0u; i < p.work; i++) x = x * 1664525u + (x >> 7);
  // red: vertex attribute and push constant, green: uniform buffer in both stages, blue: storage buffer in both stages, alpha: texture
  c = vec4(v.x + p.value, u.value.x + v.y, s.value[p.index].x + v.z, texelFetch(t, ivec2(gl_FragCoord.xy) & 7, 0).x * 255.0) * (x == 0u ? 0.0 : 1.0);
}
#endif
