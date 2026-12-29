#!/bin/sh
# Makes clear_spirv.h, finish_spirv.h and look_spirv.h. Needs the Vulkan SDK; run it after a change of a .glsl file.
set -e
cd "$(dirname "$0")"
glslang=${GLSLANG:-C:/VulkanSDK/Bin/glslangValidator.exe}
out=../clear_spirv.h
echo "// Made by shaders/build.sh from shaders/clear.glsl." > $out
make() {
    "$glslang" -V --target-env vulkan1.1 --quiet -g0 -S $2 $3 --vn $1 -o temp.h clear.glsl
    grep -v '#pragma\|^	*//' temp.h >> $out
    rm temp.h
}
make CLEAR_VERTEX vert -DVERTEX
make CLEAR_FLOAT frag -DTYPE=vec4
make CLEAR_INT frag -DTYPE=ivec4
make CLEAR_UINT frag -DTYPE=uvec4

out=../finish_spirv.h
echo "// Made by shaders/build.sh from shaders/finish.glsl and the files named with it in shaders/build.sh." > $out
compute() {
    "$glslang" -V --target-env vulkan1.1 --quiet -g0 -S comp --vn $1 -o temp.h $2
    grep -v '#pragma\|^	*//' temp.h >> $out
    rm temp.h
}
compute FINISH_COMPUTE finish.glsl
compute HDR_COMPUTE hdr.glsl
compute STEREO_COMPUTE stereo.glsl
compute BARS_COMPUTE bars.glsl

out=../look_spirv.h
echo "// Made by shaders/build.sh from shaders/look.glsl." > $out
compute LOOK_COMPUTE look.glsl
