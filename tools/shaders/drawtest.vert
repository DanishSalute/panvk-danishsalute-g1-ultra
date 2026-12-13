#version 450
// A grid of small triangles, one grid per instance, each a bit closer and shifted. No vertex buffers needed.
layout(push_constant) uniform P { int cols; int rows; int layers; float shift; } p;
layout(location = 0) out vec4 col;
void main() {
  int q = gl_VertexIndex / 6, c = gl_VertexIndex % 6, l = gl_InstanceIndex;
  vec2 o = vec2(c == 1 || c == 4 || c == 5 ? 1 : 0, c == 2 || c == 3 || c == 5 ? 1 : 0);
  vec2 g = (vec2(q % p.cols, q / p.cols) + o * 0.8) / vec2(p.cols, p.rows);
  gl_Position = vec4(g * 2.0 - 1.0 + p.shift * l, 1.0 - (l + 1.0) / (p.layers + 2.0), 1);
  col = vec4(fract(q * 0.013 + l * 0.37), fract(q * 0.0071), fract(l * 0.29 + c * 0.11), 1);
}
