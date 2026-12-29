# macOS (arm64 or x86_64; tools/release_others.py joins the two) with Xcode Clang.
#   cmake -S . -B build-macos -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/macos.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo
#   ninja -C build-macos paper-cut-encore
# Optional overrides: -DCMAKE_OSX_ARCHITECTURES=x86_64 -DPCE_MOLTENVK_LIB=/path/to/libMoltenVK.a

set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_MACOSX_RPATH ON)
if(NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target macOS architectures (arm64 or x86_64)")
endif()
if(NOT CMAKE_SYSTEM_PROCESSOR)
  list(LENGTH CMAKE_OSX_ARCHITECTURES _pce_arch_count)
  if(_pce_arch_count EQUAL 1)
    set(CMAKE_SYSTEM_PROCESSOR "${CMAKE_OSX_ARCHITECTURES}")
  elseif(CMAKE_HOST_SYSTEM_PROCESSOR)
    set(CMAKE_SYSTEM_PROCESSOR "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  endif()
endif()
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS deployment target")
endif()
