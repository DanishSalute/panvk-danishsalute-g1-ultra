#version 450
layout(constant_id = 0) const int MODE = 0;
layout(location = 0) in vec2 uv; layout(location = 1) in vec4 c;
layout(location = 0) out vec4 o0; layout(location = 1) out vec4 o1; layout(location = 2) out vec4 o2; layout(location = 3) out vec4 o3;
layout(set = 0, binding = 0) uniform sampler2D t[4]; layout(set = 0, binding = 1) uniform U { vec4 v[64]; } u;
void main() {
  vec4 r = c;
  if (MODE == 1) for (int i = 0; i < 24; i++) r = r * r.yzwx + vec4(0.1, 0.2, 0.3, 0.4);       // arithmetic
  if (MODE == 2) r += texture(t[0], uv) + texture(t[1], uv * 1.1) + texture(t[2], uv * 1.2) + texture(t[3], uv * 1.3); // textures side by side
  if (MODE == 3) { vec2 q = uv; for (int i = 0; i < 4; i++) q += texture(t[i], q).xy * 0.01; r.xy += q; } // each texture read waits for the one before
  if (MODE == 4) r += u.v[0] + u.v[7] * u.v[12] + u.v[20] * u.v[33] + u.v[41] * u.v[50] + u.v[63];        // constants
  if (MODE == 5 && texture(t[0], uv).x < 0.3) discard;                                         // alpha test
  if (MODE == 6) { r += texture(t[0], uv); o1 = r.yzwx; o2 = r.zwxy; o3 = r.wxyz; }            // four images at once
  if (MODE == 7) { mediump vec4 h = c; for (int i = 0; i < 24; i++) h = h * h.yzwx + vec4(0.1, 0.2, 0.3, 0.4); r = h; } // arithmetic again, half precision is enough
  o0 = fract(r) * 0.0079; // two steps of 255, so 60 layers add up without reaching white
}
