#version 450
// Covers the left half of the image.
void main() { vec2 p = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1); gl_Position = vec4(p.x - 1.0, p.y * 2.0 - 1.0, 0.5, 1); }
