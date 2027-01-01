cmake_minimum_required(VERSION 3.25)
project(paper_cut_encore C CXX ASM)
if(APPLE)
  enable_language(OBJC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Dev)
endif()
# Dev: quick to build, with line numbers for crash reports.
set(CMAKE_C_FLAGS_DEV "-O1 -gline-tables-only")
set(CMAKE_CXX_FLAGS_DEV "-O1 -gline-tables-only")
# RelWithDebInfo: full -O3 optimization with compact line tables for crash backtraces.
set(CMAKE_C_FLAGS_RELWITHDEBINFO "-O3 -gline-tables-only -DNDEBUG" CACHE STRING "C flags for RelWithDebInfo" FORCE)
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O3 -gline-tables-only -DNDEBUG" CACHE STRING "C++ flags for RelWithDebInfo" FORCE)
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "The game's source needs Clang (see docs/BUILDING.md).")
endif()

# A package names no folder of the computer that made it: the source files count from here. On Windows with -DPCE_PACKAGE=ON
# only, for a release's build, as switching it compiles everything anew.
option(PCE_PACKAGE "Leave this computer's folders out of the program" OFF)
if(PCE_PACKAGE OR NOT WIN32)
  add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=>")
endif()

# Cross-platform SDL3 backend (used on Linux, macOS, Android, iOS).
set(PCE_USE_SDL3 OFF)
if(NOT WIN32)
  set(PCE_USE_SDL3 ON)
endif()

# Vulkan headers: use PCE_VULKAN if set (Windows Vulkan SDK), otherwise find_package or system include.
set(PCE_VULKAN "$ENV{PCE_VULKAN}" CACHE PATH "Folder of the Vulkan SDK (only its headers are used)")
set(PCE_VULKAN_INCLUDE_DIRS)
if(PCE_VULKAN AND EXISTS "${PCE_VULKAN}/Include/vulkan/vulkan_core.h")
  list(APPEND PCE_VULKAN_INCLUDE_DIRS "${PCE_VULKAN}/Include")
elseif(PCE_VULKAN AND EXISTS "${PCE_VULKAN}/include/vulkan/vulkan_core.h")
  list(APPEND PCE_VULKAN_INCLUDE_DIRS "${PCE_VULKAN}/include")
else()
  find_package(Vulkan QUIET)
  if(Vulkan_INCLUDE_DIRS)
    list(APPEND PCE_VULKAN_INCLUDE_DIRS ${Vulkan_INCLUDE_DIRS})
  elseif(EXISTS "/opt/homebrew/include/vulkan/vulkan_core.h")
    list(APPEND PCE_VULKAN_INCLUDE_DIRS "/opt/homebrew/include")
  elseif(EXISTS "/usr/local/include/vulkan/vulkan_core.h")
    list(APPEND PCE_VULKAN_INCLUDE_DIRS "/usr/local/include")
  elseif(EXISTS "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK/include/vulkan/vulkan_core.h")
    list(APPEND PCE_VULKAN_INCLUDE_DIRS "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK/include")
  elseif(EXISTS "/tmp/moltenvk/MoltenVK/MoltenVK/include/vulkan/vulkan_core.h")
    list(APPEND PCE_VULKAN_INCLUDE_DIRS "/tmp/moltenvk/MoltenVK/MoltenVK/include")
  endif()
endif()

# Every part that sees a game header is built with the same settings: MATCHING=0 turns the decomp's matching tricks off.
add_library(pce_settings INTERFACE)
target_compile_definitions(pce_settings INTERFACE MATCHING=0 ENCORE=1)
if(PCE_USE_SDL3)
  target_compile_definitions(pce_settings INTERFACE PCE_USE_SDL3=1)
endif()
target_compile_options(pce_settings INTERFACE
  $<$<COMPILE_LANGUAGE:C,CXX>:-fsigned-char -fno-strict-aliasing -fno-finite-loops -fno-delete-null-pointer-checks -fwrapv -w -ferror-limit=0>
  # SIMDe replaces the compiler's arm_neon.h where there is none.
  $<$<COMPILE_LANGUAGE:C,CXX>:SHELL:-isystem ${PROJECT_SOURCE_DIR}/sdk/simd>)
target_include_directories(pce_settings SYSTEM INTERFACE extern)
# The processor that is built for: on a Mac the one that was asked for, which needn't be this Mac's.
set(PCE_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
  set(PCE_PROCESSOR "${CMAKE_OSX_ARCHITECTURES}")
endif()
if(PCE_PROCESSOR MATCHES ";")
  message(FATAL_ERROR "One processor for each build: tools/release_others.py joins two apps for Macs into one")
endif()
if(APPLE AND PCE_PROCESSOR STREQUAL "x86_64")
  # Apple's compiler passes an object that can be copied plainly, but not moved, by an older rule here: on the stack, not by its
  # address. The scripts' engine calls with the address, as all other systems have it (as::ContextHandle, for one).
  add_compile_options($<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-fclang-abi-compat=latest>)
endif()
if(NOT PCE_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  # Scripts keep vectors at addresses that are multiples of 4 or 8. The console's processor does not mind; here the
  # compiler must not use the instructions that need multiples of 16.
  target_compile_options(pce_settings INTERFACE
    $<$<COMPILE_LANGUAGE:C,CXX>:-msse4.2 -mfma -mf16c -fmax-type-align=8>)
endif()
target_include_directories(pce_settings INTERFACE sdk/include game/include game/lib/angelscript/include)

if(PCE_USE_SDL3)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  if(IOS OR ANDROID)
    set(SDL_VULKAN ON CACHE BOOL "" FORCE)
    set(SDL_METAL ON CACHE BOOL "" FORCE)
  endif()
  add_subdirectory(extern/SDL EXCLUDE_FROM_ALL)
endif()

file(GLOB AS_SOURCES CONFIGURE_DEPENDS game/lib/angelscript/source/*.cpp)
file(GLOB_RECURSE AS_ADDONS CONFIGURE_DEPENDS game/lib/angelscript/add_on/*.cpp)
if(PCE_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  list(APPEND AS_SOURCES game/lib/angelscript/source/as_callfunc_arm64_gcc.S)
endif()
add_library(angelscript OBJECT ${AS_SOURCES} ${AS_ADDONS})
target_link_libraries(angelscript PUBLIC pce_settings)
if(UNIX AND NOT APPLE)
  target_compile_options(angelscript PRIVATE -fPIC)
endif()

# features/: what the port adds to the game goes in there, not into game/ (docs/FEATURES.md).
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS game/src/*.cpp features/*.cpp)
if(NOT WIN32)
  # ELF .init_array and Mach-O __mod_init_func run constructors first-to-last (opposite of MinGW PE .ctors).
  # Match tools/link.py's execution order: unlisted files first, then tools/link_order.txt ascending.
  file(STRINGS "${PROJECT_SOURCE_DIR}/tools/link_order.txt" _pce_link_order_lines)
  set(_pce_ordered_game)
  set(_pce_listed_set)
  foreach(_line IN LISTS _pce_link_order_lines)
    string(STRIP "${_line}" _rel)
    if(_rel AND NOT _rel MATCHES "^#")
      set(_abs "${PROJECT_SOURCE_DIR}/${_rel}")
      if(_abs IN_LIST GAME_SOURCES)
        list(APPEND _pce_ordered_game "${_abs}")
        list(APPEND _pce_listed_set "${_abs}")
      endif()
    endif()
  endforeach()
  set(_pce_unlisted_game ${GAME_SOURCES})
  if(_pce_listed_set)
    list(REMOVE_ITEM _pce_unlisted_game ${_pce_listed_set})
  endif()
  list(SORT _pce_unlisted_game)
  set(GAME_SOURCES ${_pce_unlisted_game} ${_pce_ordered_game})
endif()
if(APPLE)
  list(APPEND GAME_SOURCES features/tool_kit/video_apple.mm features/save_sync/place_apple.mm)
  set_source_files_properties(features/tool_kit/video_apple.mm features/save_sync/place_apple.mm PROPERTIES
    COMPILE_OPTIONS "-fobjc-arc"
    SKIP_PRECOMPILE_HEADERS ON)
endif()
add_library(game OBJECT ${GAME_SOURCES})
target_include_directories(game PRIVATE extern/core/include features)
# features/paper_cut answers what Paper Cut's own code asks of its game (extern/paper_cut) and draws its Dear ImGui.
# Its launcher has a window of its own before the game, and its controllers are SDL's.
target_include_directories(game PRIVATE extern/paper_cut/include extern/paper_cut/settings extern/paper_cut/src/common
  extern/core/third_party/imgui features/paper_cut features/paper_cut/stand_in extern/SDL/include)
target_compile_definitions(game PRIVATE PORT_GAME_TEXT_UTF8=1)
target_link_libraries(game PUBLIC pce_settings)
target_precompile_headers(game PRIVATE sdk/include/pce/prefix.h)

# The system libraries the game calls, written by us. nn::gfx, g3d and the rest are added as they appear.
set(SDK_SOURCES)
foreach(part os mem system fs crypto util hid swkbd vi gfx g3d font audio movie nlib vfx)
  file(GLOB_RECURSE PART_SOURCES CONFIGURE_DEPENDS sdk/src/${part}/*.cpp sdk/src/${part}/*.c sdk/src/${part}/*.S)
  list(APPEND SDK_SOURCES ${PART_SOURCES})
endforeach()
add_library(sdk OBJECT ${SDK_SOURCES})
target_link_libraries(sdk PUBLIC pce_settings)
target_include_directories(sdk PRIVATE sdk/src extern/stb extern/opus/include ${PCE_VULKAN_INCLUDE_DIRS})
if(APPLE OR (WIN32 AND PCE_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$"))  # (sdk/include/pce/prefix.h says why)
  target_compile_options(sdk PRIVATE "-Dstatic_assert(...)=")
endif()

file(GLOB ZSTD_SOURCES extern/zstd/lib/common/*.c extern/zstd/lib/decompress/*.c)
add_library(zstd OBJECT ${ZSTD_SOURCES})
target_compile_definitions(zstd PRIVATE ZSTD_DISABLE_ASM)
target_compile_options(zstd PRIVATE -O3)

file(GLOB_RECURSE OPUS_SOURCES extern/opus/*.c)
add_library(opus OBJECT ${OPUS_SOURCES})
target_compile_definitions(opus PRIVATE OPUS_BUILD VAR_ARRAYS HAVE_LRINT HAVE_LRINTF)
target_compile_options(opus PRIVATE -O3 -w)
target_include_directories(opus PRIVATE extern/opus/include extern/opus/celt extern/opus/silk extern/opus/silk/float extern/opus/src)

# Dear ImGui + SDL3 backends (shared with extern/core's launcher).
set(PCE_IMGUI_DIR extern/core/third_party/imgui)
add_library(imgui OBJECT
  ${PCE_IMGUI_DIR}/imgui.cpp
  ${PCE_IMGUI_DIR}/imgui_draw.cpp
  ${PCE_IMGUI_DIR}/imgui_tables.cpp
  ${PCE_IMGUI_DIR}/imgui_widgets.cpp
  ${PCE_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
  ${PCE_IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_compile_options(imgui PRIVATE -O3 -w)
target_include_directories(imgui PUBLIC ${PCE_IMGUI_DIR} ${PCE_IMGUI_DIR}/backends PRIVATE extern/SDL/include)

# What Paper Cut Encore shares with Paper Cut.
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS extern/core/src/*.cpp)
# (its short launcher is out: Paper Cut's own is in extern/paper_cut)
list(FILTER CORE_SOURCES EXCLUDE REGEX "/src/launcher/")
add_library(core OBJECT ${CORE_SOURCES})
target_include_directories(core PRIVATE extern/opus/include ${PCE_IMGUI_DIR} ${PCE_IMGUI_DIR}/backends extern/SDL/include)
target_link_libraries(core PUBLIC pce_settings)
target_include_directories(core PUBLIC extern/core/include)

include(cmake/paper_cut.cmake)

file(GLOB HOST_SOURCES CONFIGURE_DEPENDS host/src/*.cpp host/src/vulkan/*.cpp)
if(APPLE)
  list(APPEND HOST_SOURCES host/src/voice_apple.mm host/src/music_apple.mm)
  set_source_files_properties(host/src/voice_apple.mm host/src/music_apple.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()
add_library(host OBJECT ${HOST_SOURCES})
target_link_libraries(host PUBLIC pce_settings)
target_include_directories(host PRIVATE host/src features extern/core/include ${PCE_VULKAN_INCLUDE_DIRS})
if(PCE_USE_SDL3)
  target_include_directories(host PRIVATE extern/SDL/include)
endif()

# tools/link.py links these objects on Windows: it writes stand-ins for the functions that nobody has written yet.
add_custom_target(objects DEPENDS game angelscript sdk host zstd core paper_cut opus imgui)
if(WIN32)
  add_dependencies(objects zlib-ng)
endif()
include(cmake/recomp_achievements.cmake)
include(cmake/libvpx.cmake)

# --- Non-Windows native executable / shared library targets ---
if(NOT WIN32)
  find_package(Threads REQUIRED)
  # (the files that wait, as tools/link.py leaves them out on Windows)
  file(STRINGS features/paper_cut/waiting.txt PAPER_CUT_WAITING REGEX "^[^#]")
  set(PAPER_CUT_OBJECTS $<TARGET_OBJECTS:paper_cut>)
  foreach(name ${PAPER_CUT_WAITING})
    string(REPLACE "." "\\." name "${name}")
    set(PAPER_CUT_OBJECTS $<FILTER:${PAPER_CUT_OBJECTS},EXCLUDE,/extern/paper_cut/${name}\\.o>)
  endforeach()
  set(PCE_ALL_OBJECTS
    $<TARGET_OBJECTS:host>
    $<TARGET_OBJECTS:sdk>
    $<TARGET_OBJECTS:game>
    $<TARGET_OBJECTS:angelscript>
    $<TARGET_OBJECTS:zstd>
    $<TARGET_OBJECTS:core>
    ${PAPER_CUT_OBJECTS}
    $<TARGET_OBJECTS:opus>
    $<TARGET_OBJECTS:imgui>
    $<TARGET_OBJECTS:recomp_achievements>
    $<TARGET_OBJECTS:vpx>)

  # Note: ELF .init_array / Mach-O __mod_init_func run constructors in link order (first-to-last),
  # whereas MinGW PE .ctors runs last-to-first. Sort game/angelscript/host objects at link time when
  # building the final target.
  set(PCE_ORDERED_LINK_INPUTS ${PCE_ALL_OBJECTS})

  if(ANDROID)
    # SDLActivity loads libmain.so and calls SDL_main.
    add_library(main SHARED ${PCE_ORDERED_LINK_INPUTS})
    target_link_libraries(main PRIVATE SDL3::SDL3-static Threads::Threads android log dl mediandk m z)
    target_link_options(main PRIVATE "-Wl,--no-undefined" "-Wl,--allow-multiple-definition"
      "-Wl,--version-script=${PROJECT_SOURCE_DIR}/cmake/local_new.map")
    set_property(TARGET main APPEND PROPERTY LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cmake/local_new.map")
    if("${CMAKE_ANDROID_ARCH_ABI}${ANDROID_ABI}" MATCHES "arm64-v8a")
      # A graphics driver of the player's own (host/src/android_driver.c). libadrenotools stays a library of its own: it finds
      # the linker's inside by reading dlopen's code, which in libmain.so would be the wrapper.
      include(FetchContent)
      FetchContent_Declare(adrenotools
        GIT_REPOSITORY https://github.com/bylaws/libadrenotools.git
        GIT_TAG 8fae8ce254dfc1344527e05301e43f37dea2df80
        GIT_SUBMODULES lib/linkernsbypass
        SOURCE_SUBDIR sources-only)
      FetchContent_MakeAvailable(adrenotools)
      if(NOT CMAKE_ANDROID_ARCH_ABI)
        set(CMAKE_ANDROID_ARCH_ABI arm64-v8a)
      endif()
      set(PCE_SHARED ${BUILD_SHARED_LIBS})
      set(BUILD_SHARED_LIBS ON)
      add_subdirectory(${adrenotools_SOURCE_DIR} ${adrenotools_BINARY_DIR} EXCLUDE_FROM_ALL)
      set(BUILD_SHARED_LIBS ${PCE_SHARED})
      target_sources(main PRIVATE host/src/android_driver.c)
      target_include_directories(main PRIVATE extern/paper_cut/include ${adrenotools_SOURCE_DIR}/include)
      target_link_options(main PRIVATE "LINKER:--wrap=dlopen" "LINKER:--wrap=dlclose")
    endif()
  elseif(IOS)
    add_executable(paper-cut-encore MACOSX_BUNDLE ${PCE_ORDERED_LINK_INPUTS})
    target_link_libraries(paper-cut-encore PRIVATE SDL3::SDL3-static Threads::Threads z)
    include(port/ios/ios.cmake)
  elseif(APPLE)
    add_executable(paper-cut-encore MACOSX_BUNDLE ${PCE_ORDERED_LINK_INPUTS})
    target_link_libraries(paper-cut-encore PRIVATE SDL3::SDL3-static Threads::Threads z)
    include(port/macos/macos.cmake)
  else()
    # Linux: link libc++/libc++abi statically so cmake/local_new.map can keep the game's operator new/delete
    # strictly local (preventing dlopen'd Vulkan/LLVM/audio libraries from allocating on mem::Manager while
    # keeping all std::string/filesystem allocations inside the executable on the same heap).
    add_executable(paper-cut-encore ${PCE_ORDERED_LINK_INPUTS})
    target_link_libraries(paper-cut-encore PRIVATE SDL3::SDL3-static Threads::Threads dl m z)
    target_link_options(paper-cut-encore PRIVATE "-rdynamic"
      "-Wl,--version-script=${PROJECT_SOURCE_DIR}/cmake/local_new.map"
      "-nostdlib++" "-Wl,-Bstatic" "-lc++" "-lc++abi" "-Wl,-Bdynamic")
    set_property(TARGET paper-cut-encore APPEND PROPERTY LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cmake/local_new.map")
  endif()

  # Ensure host/src/early.cpp constructor(101) runs first on ELF/Mach-O; sort game sources by link_order.txt.
  # Also ensure -fPIC for Android shared library and Linux PIE.
  foreach(tgt angelscript game sdk host zstd core paper_cut opus imgui recomp_achievements vpx)
    set_property(TARGET ${tgt} PROPERTY POSITION_INDEPENDENT_CODE ON)
  endforeach()
endif()
