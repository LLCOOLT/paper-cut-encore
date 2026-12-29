# Source this in Git Bash: the paths of the build tools on this machine. Override any of them beforehand.
# local/env.sh, which git doesn't know, may set them, too.
_pce_own="$(dirname "${BASH_SOURCE[0]:-$0}")/../local/env.sh"; [ ! -f "$_pce_own" ] || . "$_pce_own"; unset _pce_own
export PCE_MINGW="${PCE_MINGW:-C:/tools/llvm-mingw}"
export PCE_CMAKE="${PCE_CMAKE:-C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe}"
export PCE_NINJA="${PCE_NINJA:-ninja}"
export PCE_VULKAN="${PCE_VULKAN:-C:/VulkanSDK}"
