# The decoder of the game's films (extern/libvpx, whose README says where it is from): plain C, and on arm64 the
# library's own code for that processor.
# To be included after the target "objects".
file(GLOB_RECURSE VPX_SOURCES ${PROJECT_SOURCE_DIR}/extern/libvpx/*.c)
if(PCE_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  # The library's code for this processor: a phone needs less than half the time for a picture with it.
  set(VPX_CONFIG ${PROJECT_SOURCE_DIR}/extern/libvpx/arm64)
else()
  set(VPX_CONFIG)
  list(FILTER VPX_SOURCES EXCLUDE REGEX "/arm/|aarch64")
endif()
add_library(vpx OBJECT ${VPX_SOURCES})
target_include_directories(vpx PRIVATE ${VPX_CONFIG} ${PROJECT_SOURCE_DIR}/extern/libvpx)
target_compile_options(vpx PRIVATE -O3 -w)
add_dependencies(objects vpx)
# What reads the films (sdk/src/movie) sees its headers, the reader of the files (Paper Cut's webm.h) and stb_vorbis.
set_source_files_properties(${PROJECT_SOURCE_DIR}/sdk/src/movie/pictures.cpp ${PROJECT_SOURCE_DIR}/sdk/src/movie/sound.cpp
  ${PROJECT_SOURCE_DIR}/sdk/src/movie/movie.cpp PROPERTIES
  INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/extern/libvpx;${PROJECT_SOURCE_DIR}/extern/paper_cut/include;${PROJECT_SOURCE_DIR}/extern/libs/audio_decoders")
