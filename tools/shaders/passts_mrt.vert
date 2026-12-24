#version 450
// One fullscreen triangle per layer. The layer is the instance number, and each layer lies nearer.
layout(location = 0) flat out uint layer;
void main() {
  vec2 p = vec2(float(gl_VertexIndex << 1 & 2), float(gl_VertexIndex & 2));
  layer = uint(gl_InstanceIndex);
  gl_Position = vec4(p * 2.0 - 1.0, 1.0 - float(gl_InstanceIndex + 1) / 1024.0, 1.0);
}
