# Builds the library into lib/SYSTEM/, from where the game loads it. In this folder:
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# In a copy of this folder elsewhere, add -DAPI_FOLDER=.../features/code_mods, where papercut_mod_api.h is.
cmake_minimum_required(VERSION 3.20)
project(hello_library C)

set(API_FOLDER "${CMAKE_CURRENT_LIST_DIR}/../../../features/code_mods" CACHE PATH "The folder of papercut_mod_api.h")

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" PROCESSOR)
if(PROCESSOR MATCHES "arm64|aarch64")
    set(CPU arm64)
else()
    set(CPU x64)
endif()
if(WIN32)
    set(SYSTEM windows-${CPU})
elseif(APPLE)
    set(SYSTEM macos)
    set(CMAKE_SHARED_LIBRARY_SUFFIX .dylib)
elseif(ANDROID)
    set(SYSTEM android-arm64)
else()
    set(SYSTEM linux-${CPU})
endif()

add_library(hello_library SHARED src/main.c)
target_include_directories(hello_library PRIVATE "${API_FOLDER}")
set_target_properties(hello_library PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden)
foreach(KIND RUNTIME LIBRARY)
    set_target_properties(hello_library PROPERTIES ${KIND}_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_LIST_DIR}/lib/${SYSTEM}>")
endforeach()
