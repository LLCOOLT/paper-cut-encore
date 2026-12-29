// Clears some channels of a target: Vulkan's own clears always write all four.
//   glslangValidator -V --target-env vulkan1.1 -S vert -DVERTEX -o ... (see build.sh)
#version 450
#ifdef VERTEX
void main() {
    gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0, 0.0, 1.0);
}
#else
layout(push_constant) uniform Value { TYPE value; };
layout(location = 0) out TYPE color;
void main() { color = value; }
#endif
