#version 450
// Shaders of fartest.c: triangles that lie exactly on the far plane, as games draw a sky, or go through it. With extra.y = 1 on the near plane instead.
layout(push_constant) uniform P { mat4 m; vec4 colour; vec4 extra; } p;
#ifdef VS
layout(location = 0) in vec3 position;
void main() { vec4 c = p.m * vec4(position, 1.0); gl_Position = vec4(c.xy, (1.0 - p.extra.y) * c.w + p.extra.x * c.x, c.w); }
#else
layout(location = 0) out vec4 c;
void main() { c = p.colour; }
#endif
