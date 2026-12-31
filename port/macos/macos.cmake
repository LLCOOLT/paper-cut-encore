# macOS app bundle configuration for Paper Cut Encore.

set(PCE_MACOS_BUNDLE_ID "io.github.paper-cut-encore" CACHE STRING "macOS bundle identifier")
# The one version of all systems (game/include/encore/version.h); a phone takes only a higher build number for an update.
file(STRINGS ${PROJECT_SOURCE_DIR}/game/include/encore/version.h _pce_version REGEX "PCE_VERSION \"")
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _pce_version "${_pce_version}")
math(EXPR _pce_build "${CMAKE_MATCH_1} * 10000 + ${CMAKE_MATCH_2} * 100 + ${CMAKE_MATCH_3}")
set(PCE_APP_VERSION "${_pce_version}")
set(PCE_APP_BUILD "${_pce_build}")
if(CMAKE_OSX_DEPLOYMENT_TARGET)
  set(PCE_MACOS_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}")
else()
  set(PCE_MACOS_DEPLOYMENT_TARGET "13.0")
endif()

configure_file(${CMAKE_CURRENT_LIST_DIR}/Info.plist.in ${CMAKE_BINARY_DIR}/macos/Info.plist @ONLY)

set_target_properties(paper-cut-encore PROPERTIES
  MACOSX_BUNDLE TRUE
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/macos/Info.plist
  OUTPUT_NAME "paper-cut-encore"
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${PCE_MACOS_BUNDLE_ID}"
  SKIP_BUILD_RPATH TRUE
  INSTALL_RPATH "@executable_path/../Frameworks")

# Keep the game's custom operator new/delete unexported so system dylibs never interpose onto mem::g_Manager.
target_link_options(paper-cut-encore PRIVATE
  "-Wl,-unexported_symbol,__Znwm"
  "-Wl,-unexported_symbol,__Znam"
  "-Wl,-unexported_symbol,__ZdlPv"
  "-Wl,-unexported_symbol,__ZdaPv"
  "-Wl,-unexported_symbol,__ZdlPvm"
  "-Wl,-unexported_symbol,__ZdaPvm")

# The network's changes, for a room that connects again at once (Paper Cut's own file, the same as on an iPhone).
add_library(pce_macos STATIC ${PROJECT_SOURCE_DIR}/port/ios/paper_cut/netpath_apple.m)
target_compile_options(pce_macos PRIVATE -fobjc-arc)

target_link_libraries(paper-cut-encore PRIVATE
  pce_macos
  "-framework Network"
  "-framework Cocoa"
  "-framework Metal"
  "-framework QuartzCore"
  "-framework CoreGraphics"
  "-framework IOSurface"
  "-framework IOKit"
  "-framework CoreVideo"
  "-framework CoreMedia"
  "-framework CoreAudio"
  "-framework AudioToolbox"
  "-framework AVFoundation"
  "-framework AVFAudio"
  "-framework GameController"
  "-framework CoreHaptics"
  "-framework ForceFeedback"
  "-framework Carbon"
  "-framework CoreServices")

# Bundle extern/core's launcher assets (matching FindAssetsFolder() in host/src/launcher.cpp) and features/*.txt.
add_custom_command(TARGET paper-cut-encore POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory
    "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Resources"
    "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Resources/features"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${PROJECT_SOURCE_DIR}/extern/core/assets"
    "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Resources/assets"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${PROJECT_SOURCE_DIR}/extern/paper_cut/assets"
    "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Resources/assets"
  COMMAND rsync -a --include=*/ --include=*.txt --include=*.as --exclude=*
    "${PROJECT_SOURCE_DIR}/features/"
    "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Resources/features/"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/features/paper_cut/icon/encore.icns"
    "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Resources/encore.icns"
  VERBATIM
  COMMENT "Bundling launcher assets and feature texts into app Resources")

# The shader tool, which makes the game's shaders at the first start (host/src/prepare.cpp).
if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
  set(_shader_rid osx-x64)
else()
  set(_shader_rid osx-arm64)
endif()
set(PCE_SHADER_TOOL_PARTS "${PROJECT_SOURCE_DIR}/local/shaders/native/${_shader_rid}" CACHE PATH
  "What tools/shaders/native.sh made for this system")
if(EXISTS "${PCE_SHADER_TOOL_PARTS}/shader-tool.o")
  add_custom_command(TARGET paper-cut-encore POST_BUILD
    COMMAND sh ${PROJECT_SOURCE_DIR}/tools/shaders/link.sh "${PCE_SHADER_TOOL_PARTS}"
      "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/MacOS/shader-tool" VERBATIM)
else()
  message(WARNING "No shader tool in ${PCE_SHADER_TOOL_PARTS} (tools/shaders/native.sh ${_shader_rid}): "
    "this app can't make the game's shaders at its first start")
endif()

# MoltenVK: support both dynamic libMoltenVK.dylib (bundled into Contents/Frameworks) and static libMoltenVK.a / .framework.
set(PCE_MOLTENVK_LIB "" CACHE FILEPATH
  "Path to MoltenVK library (libMoltenVK.a, .framework, or libMoltenVK.dylib) for macOS; overrides auto-discovery")

set(_pce_moltenvk_dylib "")
set(_pce_moltenvk_static "")
set(_pce_moltenvk_static_fallback "/tmp/moltenvk/MoltenVK/MoltenVK/static/MoltenVK.xcframework/macos-arm64_x86_64/libMoltenVK.a")

if(PCE_MOLTENVK_LIB)
  if(EXISTS "${PCE_MOLTENVK_LIB}")
    if(PCE_MOLTENVK_LIB MATCHES "\\.dylib$")
      set(_pce_moltenvk_dylib "${PCE_MOLTENVK_LIB}")
    else()
      set(_pce_moltenvk_static "${PCE_MOLTENVK_LIB}")
    endif()
  else()
    message(WARNING "PCE_MOLTENVK_LIB was set to '${PCE_MOLTENVK_LIB}', but that path does not exist; falling back to auto-discovery.")
  endif()
endif()

if(NOT _pce_moltenvk_dylib AND NOT _pce_moltenvk_static)
  set(_pce_moltenvk_dylib_hints /opt/homebrew/lib /usr/local/lib)
  if(DEFINED ENV{VULKAN_SDK} AND NOT "$ENV{VULKAN_SDK}" STREQUAL "")
    list(APPEND _pce_moltenvk_dylib_hints "$ENV{VULKAN_SDK}/lib")
  endif()
  if(DEFINED ENV{HOME} AND NOT "$ENV{HOME}" STREQUAL "")
    list(APPEND _pce_moltenvk_dylib_hints "$ENV{HOME}/VulkanSDK/macOS/lib")
  endif()
  list(APPEND _pce_moltenvk_dylib_hints /tmp/moltenvk/MoltenVK/MoltenVK/dynamic/dylib/macOS)

  find_library(PCE_MOLTENVK_DYLIB NAMES libMoltenVK.dylib HINTS ${_pce_moltenvk_dylib_hints})
  if(PCE_MOLTENVK_DYLIB)
    set(_pce_moltenvk_dylib "${PCE_MOLTENVK_DYLIB}")
  elseif(EXISTS "${_pce_moltenvk_static_fallback}")
    set(_pce_moltenvk_static "${_pce_moltenvk_static_fallback}")
  endif()
endif()

if(_pce_moltenvk_dylib)
  message(STATUS "Bundling dynamic MoltenVK: ${_pce_moltenvk_dylib}")
  target_link_options(paper-cut-encore PRIVATE "-Wl,-rpath,@executable_path/../Frameworks")
  # Keep install_name_tool behind an otool check so we never modify (and invalidate the signature of) an already-correct binary.
  add_custom_command(TARGET paper-cut-encore POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Frameworks"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_pce_moltenvk_dylib}"
      "$<TARGET_BUNDLE_CONTENT_DIR:paper-cut-encore>/Frameworks/libMoltenVK.dylib"
    COMMAND /bin/sh -c "otool -l \"$1\" 2>/dev/null | grep -Fq 'path @executable_path/../Frameworks ' || install_name_tool -add_rpath '@executable_path/../Frameworks' \"$1\" 2>/dev/null || true" _ "$<TARGET_FILE:paper-cut-encore>"
    VERBATIM
    COMMENT "Bundling libMoltenVK.dylib into app Frameworks")
elseif(_pce_moltenvk_static)
  if(_pce_moltenvk_static MATCHES "\\.framework$")
    message(STATUS "Linking MoltenVK framework: ${_pce_moltenvk_static}")
    get_filename_component(_pce_moltenvk_fw_dir "${_pce_moltenvk_static}" DIRECTORY)
    target_link_libraries(paper-cut-encore PRIVATE "-F${_pce_moltenvk_fw_dir}" "-framework MoltenVK" "-framework Accelerate")
  else()
    message(STATUS "Linking static MoltenVK: ${_pce_moltenvk_static}")
    target_link_libraries(paper-cut-encore PRIVATE "${_pce_moltenvk_static}" "-framework Accelerate")
    target_link_options(paper-cut-encore PRIVATE "-Wl,-u,_vkGetInstanceProcAddr")
  endif()
else()
  message(WARNING
    "MoltenVK was not found (checked dynamic libMoltenVK.dylib in /opt/homebrew/lib, /usr/local/lib, "
    "$VULKAN_SDK/lib, ~/VulkanSDK/macOS/lib, /tmp/moltenvk/MoltenVK/MoltenVK/dynamic/dylib/macOS, "
    "and static libMoltenVK.a via PCE_MOLTENVK_LIB or ${_pce_moltenvk_static_fallback}). "
    "The app bundle will build, but Vulkan initialization will fail at runtime unless MoltenVK is installed "
    "or provided via -DPCE_MOLTENVK_LIB=<path>.")
endif()
