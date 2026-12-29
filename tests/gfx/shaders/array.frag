#version 450
layout(set = 2, binding = 32) uniform sampler2DArray picture;
layout(location = 0) in vec4 uv;
layout(location = 0) out vec4 result;
void main() { result = textureLod(picture, uv.xyw, uv.z); }
