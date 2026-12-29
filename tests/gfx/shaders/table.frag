#version 450
#extension GL_EXT_nonuniform_qualifier : require
// Textures by handle, the way the translated shaders do it: the texture's index in the low 20 bits, the sampler's above.
layout(set = 0, binding = 20) uniform Block { uvec4 handles[4]; };
layout(set = 4, binding = 0) uniform texture2D pictures[0x8100];
layout(set = 4, binding = 1) uniform textureCube cubes[0x8100];
layout(set = 4, binding = 2) uniform texture2DArray arrays[0x8100];
layout(set = 5, binding = 0) uniform sampler samplers[0x200];
layout(location = 0) in vec4 uv;
layout(location = 0) out vec4 result;
void main() {
    // A handle for each quarter of the picture, so that neighbours use different ones.
    uvec4 h = handles[uint(uv.x >= 0.5) + 2u * uint(uv.y >= 0.5)];
    uint t = h.x & 0xfffff, s = h.x >> 20;
    if (h.y == 0) {
        result = textureLod(nonuniformEXT(sampler2D(pictures[t], samplers[s])), uv.xy, 0);
    } else if (h.y == 1) {
        result = textureLod(nonuniformEXT(samplerCube(cubes[t], samplers[s])), vec3(0, 0, 1), 0);
    } else {
        result = textureLod(nonuniformEXT(sampler2DArray(arrays[t], samplers[s])), vec3(uv.xy, 1), 0);
    }
}
