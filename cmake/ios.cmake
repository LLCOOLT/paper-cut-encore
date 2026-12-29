# iOS (arm64) with Xcode command-line tools on a Mac.
#   cmake -S . -B build-ios -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/ios.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo
#   PCE_IOS_PLATFORM: OS (physical device, default) or SIMULATOR (Apple silicon Mac).

set(CMAKE_SYSTEM_NAME iOS)
set(CMAKE_SYSTEM_PROCESSOR arm64)
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET 15.0 CACHE STRING "")

if(NOT DEFINED PCE_IOS_PLATFORM)
  if(DEFINED ENV{PCE_IOS_PLATFORM})
    set(PCE_IOS_PLATFORM $ENV{PCE_IOS_PLATFORM})
  else()
    set(PCE_IOS_PLATFORM OS)
  endif()
endif()
set(PCE_IOS_PLATFORM ${PCE_IOS_PLATFORM} CACHE STRING "OS (device) or SIMULATOR")
set(ENV{PCE_IOS_PLATFORM} ${PCE_IOS_PLATFORM})

if(PCE_IOS_PLATFORM STREQUAL "SIMULATOR")
  set(CMAKE_OSX_SYSROOT iphonesimulator CACHE STRING "")
  set(_pce_sdk iphonesimulator)
else()
  set(CMAKE_OSX_SYSROOT iphoneos CACHE STRING "")
  set(_pce_sdk iphoneos)
endif()

execute_process(COMMAND xcrun --sdk ${_pce_sdk} --show-sdk-path
  OUTPUT_VARIABLE _pce_sdk_path OUTPUT_STRIP_TRAILING_WHITESPACE)
if(_pce_sdk_path)
  set(CMAKE_FIND_ROOT_PATH ${_pce_sdk_path})
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_FRAMEWORK FIRST)
set(ENV{PKG_CONFIG_LIBDIR} "${_pce_sdk_path}/usr/lib/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
