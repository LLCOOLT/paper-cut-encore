#version 450
layout(location = 0) in vec4 position;
layout(location = 1) in uvec4 index;
layout(location = 2) in uvec4 missing;
layout(location = 0) out vec4 outColor;
void main() { gl_Position = position; outColor = vec4(index.x == 3, index.w == 200, missing.x == 0, 1); }
