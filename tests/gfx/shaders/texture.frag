#version 450
// Texture 3 of the pixel stage.
layout(set = 2, binding = 35) uniform sampler2D picture;
layout(location = 0) in vec4 uv;
layout(location = 0) out vec4 result;
void main() { result = textureLod(picture, uv.xy, uv.z); }
