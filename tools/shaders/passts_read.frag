#version 450
// Reads the previous pass's picture (the centre pixel) and writes it plus one,
// so pass i of a chain must hold i+1 when every wait between passes is honoured.
layout(set = 0, binding = 0) uniform usampler2D prev;
layout(location = 0) out uint o;
void main() { o = texture(prev, vec2(0.5)).r + 1u; }
