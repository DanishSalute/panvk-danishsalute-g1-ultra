#version 450
layout(constant_id = 0) const float ID = 0;
layout(set = 0, binding = 0) uniform U { vec4 v; } u; layout(set = 1, binding = 0) uniform D { vec4 v; } d;
layout(push_constant) uniform P { float v; } p;
layout(location = 0) flat in float blue; layout(location = 0) out vec4 c;
void main() { c = vec4(u.v.x + d.v.x * 0.5, p.v, blue, ID); }
