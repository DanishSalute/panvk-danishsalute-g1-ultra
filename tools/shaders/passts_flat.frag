#version 450
// No read of the previous pass: writes the constant 1 over the whole target.
layout(location = 0) out uint o;
void main() { o = 1u; }
