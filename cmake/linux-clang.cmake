# Linux (x86_64 or arm64) with Clang, libc++, and lld.
#   cmake -S . -B build-linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/linux-clang.cmake -DCMAKE_BUILD_TYPE=Dev
#   ninja -C build-linux paper-cut-encore
# For ARM64 on a PC: -DPCE_ARM_SYSROOT=FOLDER, a folder with the development packages of an ARM64 Ubuntu, unpacked.

if(PCE_ARM_SYSROOT)
  set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PCE_ARM_SYSROOT)
  set(CMAKE_SYSTEM_NAME Linux)
  set(CMAKE_SYSTEM_PROCESSOR aarch64)
  set(CMAKE_SYSROOT "${PCE_ARM_SYSROOT}")
  set(CMAKE_LIBRARY_ARCHITECTURE aarch64-linux-gnu)
  foreach(language C CXX ASM)
    set(CMAKE_${language}_COMPILER_TARGET aarch64-linux-gnu)
  endforeach()
  set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
  foreach(kind LIBRARY INCLUDE PACKAGE)
    set(CMAKE_FIND_ROOT_PATH_MODE_${kind} ONLY)
  endforeach()
  # (pkg-config looks for the packages there, too, and not on the PC)
  set(ENV{PKG_CONFIG_DIR} "")
  set(ENV{PKG_CONFIG_LIBDIR} "${PCE_ARM_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${PCE_ARM_SYSROOT}/usr/share/pkgconfig")
  set(ENV{PKG_CONFIG_SYSROOT_DIR} "${PCE_ARM_SYSROOT}")
endif()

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
  if(PCE_ARM_SYSROOT)
    file(GLOB _pce_llvm LIST_DIRECTORIES true "${PCE_ARM_SYSROOT}/usr/lib/llvm-*/lib")
    list(GET _pce_llvm -1 _pce_llvm)
    string(APPEND _pce_link_flags " -L${_pce_llvm}")
  endif()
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

