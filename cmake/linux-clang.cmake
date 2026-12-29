# Linux (x86_64 or arm64) with Clang, libc++, and lld.
#   cmake -S . -B build-linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-clang.cmake -DCMAKE_BUILD_TYPE=Dev
#   ninja -C build-linux paper-cut-encore

if(NOT CMAKE_C_COMPILER)
  set(CMAKE_C_COMPILER clang)
endif()
if(NOT CMAKE_CXX_COMPILER)
  set(CMAKE_CXX_COMPILER clang++)
endif()
if(NOT CMAKE_ASM_COMPILER)
  set(CMAKE_ASM_COMPILER "${CMAKE_C_COMPILER}")
endif()

# The game's struct layout static_asserts require libc++ (std::string/vector/map ABI matches Switch libc++).
# Keep -stdlib=libc++ in CMAKE_CXX_FLAGS_INIT so CMake passes it to C++ compile and link steps without polluting
# C compiler/linker checks. Do NOT pass -static-libstdc++ (that flag targets GNU libstdc++, not LLVM libc++);
# CMakeLists.txt links libc++/libc++abi statically for paper-cut-encore with -nostdlib++ -Wl,-Bstatic -lc++ -lc++abi
# so cmake/local_new.map keeps the game's operator new/delete strictly local (preventing dlopen'd Vulkan/audio
# drivers from hitting mem::Manager while keeping std::string/filesystem allocations inside the executable).
set(CMAKE_CXX_FLAGS_INIT "-stdlib=libc++")

# Vulkan is loaded dynamically at runtime via SDL_Vulkan_LoadLibrary / dlopen("libvulkan.so.1"), and SDL3 is
# built statically using Ubuntu 24.04 system backends discovered via pkg-config/find_package.
find_program(_pce_ld_lld NAMES ld.lld)
if(_pce_ld_lld)
  set(_pce_link_flags "-fuse-ld=lld")
  set(CMAKE_EXE_LINKER_FLAGS_INIT "${_pce_link_flags}")
  set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_pce_link_flags}")
  set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_pce_link_flags}")
endif()

# Resolve shared libraries co-located beside the executable (e.g. portable/AppImage bundles).
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
if(NOT DEFINED CMAKE_BUILD_RPATH)
  set(CMAKE_BUILD_RPATH "$ORIGIN")
endif()
if(NOT DEFINED CMAKE_INSTALL_RPATH)
  set(CMAKE_INSTALL_RPATH "$ORIGIN")
endif()

