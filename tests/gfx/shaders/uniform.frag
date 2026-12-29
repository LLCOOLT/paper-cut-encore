#version 450
// Constant buffer 4 of the pixel stage (stage 1, 16 bindings each).
layout(set = 0, binding = 20) uniform Block { vec4 value; };
layout(location = 0) in vec4 color;
layout(location = 0) out vec4 result;
void main() { result = value; }
