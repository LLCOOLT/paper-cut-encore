# iOS app bundle configuration for Paper Cut Encore.

set(PCE_IOS_BUNDLE_ID "io.github.paper-cut-encore" CACHE STRING "iOS bundle identifier")
set(PCE_IOS_DISPLAY_NAME "PC Encore" CACHE STRING "App name on the Home Screen")
# The one version of all systems (game/include/encore/version.h); a phone takes only a higher build number for an update.
file(STRINGS ${PROJECT_SOURCE_DIR}/game/include/encore/version.h _pce_version REGEX "PCE_VERSION \"")
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _pce_version "${_pce_version}")
math(EXPR _pce_build "${CMAKE_MATCH_1} * 10000 + ${CMAKE_MATCH_2} * 100 + ${CMAKE_MATCH_3}")
set(PCE_IOS_VERSION "${_pce_version}")
set(PCE_IOS_BUILD "${_pce_build}")
if(CMAKE_OSX_DEPLOYMENT_TARGET)
  set(PCE_IOS_DEPLOYMENT_TARGET ${CMAKE_OSX_DEPLOYMENT_TARGET})
else()
  set(PCE_IOS_DEPLOYMENT_TARGET 15.0)
endif()
if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
  set(PCE_IOS_PLATFORM_NAME iPhoneSimulator)
  set(_ios_default_identity "-")
else()
  set(PCE_IOS_PLATFORM_NAME iPhoneOS)
  set(_ios_default_identity "")
endif()
set(PCE_IOS_CODESIGN_IDENTITY "${_ios_default_identity}" CACHE STRING
  "codesign identity: '-' ad-hoc, empty unsigned, or 'Apple Development: ...'")
set(PCE_IOS_PROVISIONING_PROFILE "" CACHE FILEPATH
  "Provisioning profile embedded when signing device builds")

# Objective-C++ glue (Documents/bundle dir, native folder picker, haptics).
# (paper_cut/: Paper Cut's own iOS and Apple files, as they are: its pickers, folders, screen and network)
file(GLOB PCE_IOS_PAPER_CUT ${CMAKE_CURRENT_LIST_DIR}/paper_cut/*.m)
add_library(pce_ios STATIC ${CMAKE_CURRENT_LIST_DIR}/ios_app.mm ${CMAKE_CURRENT_LIST_DIR}/settings_app.mm
  ${CMAKE_CURRENT_LIST_DIR}/paper_cut_answers.mm ${PCE_IOS_PAPER_CUT})
target_include_directories(pce_ios PRIVATE ${CMAKE_CURRENT_LIST_DIR}/paper_cut/stand_in ${PROJECT_SOURCE_DIR}/extern/paper_cut/include)
target_compile_options(pce_ios PRIVATE -fobjc-arc)
target_link_libraries(pce_ios PRIVATE SDL3::SDL3-static "-framework Foundation" "-framework UIKit" "-framework UniformTypeIdentifiers"
  "-framework Photos" "-framework Network" "-framework CoreText")

# Keep the game's custom operator new/delete unexported so system dylibs (libTelephonyUtilDynamic, etc.)
# whose initializers run bottom-up before early.cpp never call mem::g_Manager while it is null.
target_link_options(paper-cut-encore PRIVATE
  "-Wl,-unexported_symbol,__Znwm"
  "-Wl,-unexported_symbol,__Znam"
  "-Wl,-unexported_symbol,__ZdlPv"
  "-Wl,-unexported_symbol,__ZdaPv"
  "-Wl,-unexported_symbol,__ZdlPvm"
  "-Wl,-unexported_symbol,__ZdaPvm")

# App icons generated from docs/images/icon-512.png into port/ios/icons/.
set(_ios_icon_dir ${CMAKE_CURRENT_LIST_DIR}/icons)
set(_ios_icons
  ${_ios_icon_dir}/AppIcon60x60@2x.png
  ${_ios_icon_dir}/AppIcon60x60@3x.png
  ${_ios_icon_dir}/AppIcon76x76@2x~ipad.png
  ${_ios_icon_dir}/AppIcon83.5x83.5@2x~ipad.png)
target_sources(paper-cut-encore PRIVATE ${_ios_icons})
set_property(TARGET paper-cut-encore APPEND PROPERTY LINK_DEPENDS ${_ios_icons})

# The app's page in the Settings app (settings_app.mm), copied after the link below: as a source with a place in the bundle it
# never got there.
set(_ios_settings ${CMAKE_CURRENT_LIST_DIR}/Settings.bundle/Root.plist)
set_property(TARGET paper-cut-encore APPEND PROPERTY LINK_DEPENDS ${_ios_settings})

configure_file(${CMAKE_CURRENT_LIST_DIR}/Info.plist.in ${CMAKE_BINARY_DIR}/ios/Info.plist @ONLY)

set_target_properties(paper-cut-encore PROPERTIES
  MACOSX_BUNDLE TRUE
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/ios/Info.plist
  RESOURCE "${_ios_icons}"
  OUTPUT_NAME "paper-cut-encore"
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${PCE_IOS_BUNDLE_ID})

target_link_libraries(paper-cut-encore PRIVATE
  pce_ios
  "-framework Foundation"
  "-framework UIKit"
  "-framework Metal"
  "-framework QuartzCore"
  "-framework IOSurface"
  "-framework CoreGraphics"
  "-framework CoreText"
  "-framework CoreVideo"
  "-framework CoreMedia"
  "-framework CoreMotion"
  "-framework CoreAudio"
  "-framework AudioToolbox"
  "-framework AVFoundation"
  "-framework AVFAudio"
  "-framework GameController"
  "-framework CoreHaptics"
  "-framework UniformTypeIdentifiers"
  "-framework OpenGLES")

# Bundle extern/core's launcher assets (fonts, UI strings), features/*.txt texts, AppIcon PNGs and the Settings app's page.
# (before the signing further down: the steps after the link run in the order in which they stand here)
add_custom_command(TARGET paper-cut-encore POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/extern/core/assets"
    "$<TARGET_BUNDLE_DIR:paper-cut-encore>/assets"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/extern/paper_cut/assets"
    "$<TARGET_BUNDLE_DIR:paper-cut-encore>/assets"
  COMMAND rsync -a --include=*/ --include=*.txt --include=*.as --exclude=* "${PROJECT_SOURCE_DIR}/features/"
    "$<TARGET_BUNDLE_DIR:paper-cut-encore>/features/"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_ios_icons} "$<TARGET_BUNDLE_DIR:paper-cut-encore>/"
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:paper-cut-encore>/Settings.bundle"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_ios_settings}" "$<TARGET_BUNDLE_DIR:paper-cut-encore>/Settings.bundle/Root.plist"
  VERBATIM
  COMMENT "Bundling launcher assets, feature texts, iOS app icons, and the Settings page")

# The shader tool, which makes the game's shaders on the phone itself at the first start (host/src/prepare.cpp).
if(PCE_IOS_PLATFORM_NAME STREQUAL "iPhoneSimulator")
  set(_shader_rid iossimulator-arm64)
else()
  set(_shader_rid ios-arm64)
endif()
set(PCE_SHADER_TOOL_PARTS "${PROJECT_SOURCE_DIR}/local/shaders/native/${_shader_rid}" CACHE PATH
  "What tools/shaders/native.sh made for this system")
if(EXISTS "${PCE_SHADER_TOOL_PARTS}/shader-tool.o")
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/ShaderTool.framework/ShaderTool
    COMMAND sh ${PROJECT_SOURCE_DIR}/tools/shaders/link.sh "${PCE_SHADER_TOOL_PARTS}" "${CMAKE_BINARY_DIR}/ShaderTool.framework"
    DEPENDS ${PCE_SHADER_TOOL_PARTS}/shader-tool.o ${PROJECT_SOURCE_DIR}/tools/shaders/link.sh VERBATIM)
  add_custom_target(pce_shader_tool DEPENDS ${CMAKE_BINARY_DIR}/ShaderTool.framework/ShaderTool)
  add_dependencies(paper-cut-encore pce_shader_tool)
  add_custom_command(TARGET paper-cut-encore POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/ShaderTool.framework"
      "$<TARGET_BUNDLE_DIR:paper-cut-encore>/Frameworks/ShaderTool.framework" VERBATIM)
else()
  message(WARNING "No shader tool in ${PCE_SHADER_TOOL_PARTS} (tools/shaders/native.sh ${_shader_rid} lib): "
    "this app can't make the game's shaders, they have to be copied into its folder")
endif()

# MoltenVK: static library or xcframework provided via PCE_MOLTENVK_LIB or standard paths.
set(PCE_MOLTENVK_LIB "" CACHE FILEPATH "Path to MoltenVK static lib or framework for iOS")
if(NOT PCE_MOLTENVK_LIB)
  if(PCE_IOS_PLATFORM_NAME STREQUAL "iPhoneSimulator")
    set(_mvk_slice "ios-arm64_x86_64-simulator")
    set(_mvk_slice_alt "ios-arm64-simulator")
  else()
    set(_mvk_slice "ios-arm64")
    set(_mvk_slice_alt "")
  endif()
  set(_mvk_candidates
    "/tmp/moltenvk/MoltenVK/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
    "/tmp/moltenvk/MoltenVK/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/static/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/static/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/${_mvk_slice}/libMoltenVK.a"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/${_mvk_slice}/MoltenVK.framework"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/libMoltenVK.a"
    "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK.framework")
  if(_mvk_slice_alt)
    list(APPEND _mvk_candidates
      "/tmp/moltenvk/MoltenVK/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a"
      "/tmp/moltenvk/MoltenVK/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice_alt}/MoltenVK.framework"
      "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a"
      "${PROJECT_SOURCE_DIR}/extern/moltenvk/static/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a"
      "${PROJECT_SOURCE_DIR}/extern/moltenvk/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a")
  endif()
  if(DEFINED ENV{VULKAN_SDK} AND NOT "$ENV{VULKAN_SDK}" STREQUAL "")
    list(APPEND _mvk_candidates
      "$ENV{VULKAN_SDK}/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
      "$ENV{VULKAN_SDK}/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
      "$ENV{VULKAN_SDK}/lib/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
      "$ENV{VULKAN_SDK}/lib/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
      "$ENV{VULKAN_SDK}/iOS/lib/libMoltenVK.a"
      "$ENV{VULKAN_SDK}/iOS/lib/MoltenVK.framework"
      "$ENV{VULKAN_SDK}/lib/libMoltenVK.a"
      "$ENV{VULKAN_SDK}/lib/MoltenVK.framework")
    if(_mvk_slice_alt)
      list(APPEND _mvk_candidates
        "$ENV{VULKAN_SDK}/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a"
        "$ENV{VULKAN_SDK}/lib/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a")
    endif()
  endif()
  if(DEFINED ENV{HOME} AND NOT "$ENV{HOME}" STREQUAL "")
    file(GLOB _mvk_home_candidates
      "$ENV{HOME}/VulkanSDK/*/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/libMoltenVK.a"
      "$ENV{HOME}/VulkanSDK/*/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice}/MoltenVK.framework"
      "$ENV{HOME}/VulkanSDK/*/iOS/lib/libMoltenVK.a"
      "$ENV{HOME}/VulkanSDK/*/iOS/lib/MoltenVK.framework"
      "$ENV{HOME}/VulkanSDK/iOS/lib/libMoltenVK.a"
      "$ENV{HOME}/VulkanSDK/iOS/lib/MoltenVK.framework")
    if(_mvk_slice_alt)
      file(GLOB _mvk_home_alt
        "$ENV{HOME}/VulkanSDK/*/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice_alt}/libMoltenVK.a"
        "$ENV{HOME}/VulkanSDK/*/MoltenVK/static/MoltenVK.xcframework/${_mvk_slice_alt}/MoltenVK.framework")
      list(APPEND _mvk_home_candidates ${_mvk_home_alt})
    endif()
    list(SORT _mvk_home_candidates ORDER DESCENDING)
    list(APPEND _mvk_candidates ${_mvk_home_candidates})
  endif()
  foreach(_mvk IN LISTS _mvk_candidates)
    if(EXISTS "${_mvk}")
      set(PCE_MOLTENVK_LIB "${_mvk}")
      message(STATUS "Auto-discovered MoltenVK for ${PCE_IOS_PLATFORM_NAME}: ${PCE_MOLTENVK_LIB}")
      break()
    endif()
  endforeach()
endif()
if(PCE_MOLTENVK_LIB AND EXISTS "${PCE_MOLTENVK_LIB}")
  if(PCE_MOLTENVK_LIB MATCHES "\\.framework/?$")
    string(REGEX REPLACE "/+$" "" _mvk_clean "${PCE_MOLTENVK_LIB}")
    get_filename_component(_mvk_fw_dir "${_mvk_clean}" DIRECTORY)
    target_link_libraries(paper-cut-encore PRIVATE "-F${_mvk_fw_dir}" "-framework MoltenVK")
  else()
    target_link_libraries(paper-cut-encore PRIVATE "${PCE_MOLTENVK_LIB}" "-framework Accelerate")
    target_link_options(paper-cut-encore PRIVATE "-Wl,-u,_vkGetInstanceProcAddr")
  endif()
else()
  message(WARNING
    "MoltenVK not found for ${PCE_IOS_PLATFORM_NAME} (PCE_MOLTENVK_LIB='${PCE_MOLTENVK_LIB}'). "
    "Searched /tmp/moltenvk, ${PROJECT_SOURCE_DIR}/extern/moltenvk, \$VULKAN_SDK, and \$HOME/VulkanSDK. "
    "Pass -DPCE_MOLTENVK_LIB=/path/to/libMoltenVK.a (or MoltenVK.framework) to enable Vulkan on iOS.")
endif()

if(NOT PCE_IOS_CODESIGN_IDENTITY STREQUAL "")
  add_custom_command(TARGET paper-cut-encore POST_BUILD
    COMMAND sh ${CMAKE_CURRENT_LIST_DIR}/codesign.sh "$<TARGET_BUNDLE_DIR:paper-cut-encore>"
      "${PCE_IOS_CODESIGN_IDENTITY}" "${PCE_IOS_PROVISIONING_PROFILE}"
    VERBATIM
    COMMENT "Signing $<TARGET_BUNDLE_DIR_NAME:paper-cut-encore>")
endif()

set(_ipa_dir ${CMAKE_BINARY_DIR}/ipa)
add_custom_target(paper_cut_encore_ipa
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${_ipa_dir}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${_ipa_dir}/Payload
  COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_BUNDLE_DIR:paper-cut-encore>"
    "${_ipa_dir}/Payload/$<TARGET_BUNDLE_DIR_NAME:paper-cut-encore>"
  COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/paper-cut-encore.ipa
  COMMAND ${CMAKE_COMMAND} -E chdir ${_ipa_dir} zip -qry ${CMAKE_BINARY_DIR}/paper-cut-encore.ipa Payload
  DEPENDS paper-cut-encore
  COMMENT "Packaging paper-cut-encore.ipa")
