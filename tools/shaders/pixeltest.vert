#version 450
layout(location = 0) out vec2 uv; layout(location = 1) out vec4 c;
layout(push_constant) uniform P { int layer; float depth; } p;
void main() { vec2 v = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0; gl_Position = vec4(v * 2.0 - 1.0, p.depth, 1); uv = v + p.layer * 0.013; c = vec4(v, 0.5, 0.25); }
