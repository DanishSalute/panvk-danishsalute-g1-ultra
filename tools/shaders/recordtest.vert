#version 450
// One small quad per draw. Four attributes, as in a typical game.
layout(location = 0) in vec2 pos; layout(location = 1) in float blue; layout(location = 2) in vec4 a; layout(location = 3) in vec4 b;
layout(set = 0, binding = 0) uniform U { vec4 v; } u; // vertex shaders of games read their matrices from here
layout(location = 0) flat out float outBlue;
void main() { gl_Position = vec4(pos, 0.5, 1) + (a + b) * 0.0; outBlue = blue + u.v.y; }
