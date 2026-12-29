#version 450
layout(location = 0) in vec4 position;
layout(location = 1) in vec4 uv;
layout(location = 0) out vec4 outUv;
void main() { gl_Position = position; outUv = uv; }
