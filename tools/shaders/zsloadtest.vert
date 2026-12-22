#version 450
// Six corners with every draw: one triangle (3 used) for the gradient fill,
// two triangles (6) for an axis-aligned rectangle. Depth comes from z.
layout(push_constant) uniform P { vec4 corner[6]; vec4 colour; } p;
layout(location = 0) out vec4 col;
void main() { gl_Position = p.corner[gl_VertexIndex]; col = p.colour; }
