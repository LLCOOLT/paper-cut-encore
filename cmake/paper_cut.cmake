# Paper Cut's own features, as they are: the core folder of its repository at the commit that extern/paper_cut/COMMIT names.
# Changed there and never here (tools/update_paper_cut.py). What it asks of this game is answered in features/paper_cut.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(PAPER_CUT ${PROJECT_SOURCE_DIR}/extern/paper_cut)
set(PAPER_CUT_ASSETS ${PAPER_CUT}/assets)
set(PAPER_CUT_MADE ${CMAKE_BINARY_DIR}/generated/paper_cut)
file(MAKE_DIRECTORY ${PAPER_CUT_MADE})

file(GLOB_RECURSE PAPER_CUT_SOURCES CONFIGURE_DEPENDS ${PAPER_CUT}/archipelago/*.cpp ${PAPER_CUT}/settings/*.cpp
  ${PAPER_CUT}/settings/*.c ${PAPER_CUT}/src/*.cpp ${PAPER_CUT}/src/*.c)
# The files that this game can't use: a path a line, and why behind a '#'.
file(STRINGS ${PAPER_CUT}/leave_out.txt PAPER_CUT_LEFT_OUT REGEX "^[^#]")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PAPER_CUT}/leave_out.txt)
foreach(line ${PAPER_CUT_LEFT_OUT})
  string(REGEX REPLACE "#.*" "" line "${line}")
  string(STRIP "${line}" line)
  if(line)
    list(REMOVE_ITEM PAPER_CUT_SOURCES ${PAPER_CUT}/${line})
  endif()
endforeach()

# The moves whose scripts are the GameCube game's: what steps them here, and Paper Cut's files that have them. These see that game's headers.
file(GLOB PAPER_CUT_GC_SCRIPTS CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/features/gc_scripts/*.c)
file(GLOB PAPER_CUT_GC_MOVES CONFIGURE_DEPENDS ${PAPER_CUT}/src/common/pixl_*_pc.c ${PAPER_CUT}/src/common/ko_at0_pc.c
  ${PAPER_CUT}/src/common/bros_moves_pc.c ${PAPER_CUT}/src/common/duo_team_*_pc.c)
list(APPEND PAPER_CUT_SOURCES ${PAPER_CUT_GC_SCRIPTS})
set_source_files_properties(${PAPER_CUT_GC_SCRIPTS} ${PAPER_CUT_GC_MOVES} PROPERTIES
  INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/features/gc_scripts/include"
  COMPILE_OPTIONS "-funsigned-char;-fms-extensions;-w;-include;${PROJECT_SOURCE_DIR}/features/gc_scripts/include/gc_prefix.h")
set_source_files_properties(${PAPER_CUT}/src/common/pixl_tippi_pc.c PROPERTIES COMPILE_DEFINITIONS PORT_MODS=1)
# (a timed press is this game's own there: gc_scripts.as)
set_source_files_properties(${PAPER_CUT}/src/common/pixl_battle_pc.c PROPERTIES COMPILE_DEFINITIONS pixlBtlAcPress=pixlBtlAcPressOfGameCube)

# A file as an array: const unsigned char NAME[] and NAME_size. One that isn't there is empty.
function(paper_cut_embed file name)
  set(out ${PAPER_CUT_MADE}/${name}.c)
  set(PAPER_CUT_MADE_SOURCES ${PAPER_CUT_MADE_SOURCES} ${out} PARENT_SCOPE)
  if(EXISTS ${file} AND EXISTS ${out} AND ${out} IS_NEWER_THAN ${file})
    return()
  endif()
  set(hex "00")
  set(length 0)
  if(EXISTS ${file})
    file(READ ${file} hex HEX)
    string(LENGTH "${hex}" length)
    math(EXPR length "${length} / 2")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file})
  else()
    message(STATUS "Paper Cut: ${name} is empty, there is no ${file}")
    if(EXISTS ${out})
      return()
    endif()
  endif()
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
  file(WRITE ${out} "const unsigned char ${name}[] = {${hex}};\nconst unsigned int ${name}_size = ${length};\n")
endfunction()
set(PAPER_CUT_MADE_SOURCES)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/Fredoka-Bold.ttf portFontBold)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/Fredoka-Medium.ttf portFontMedium)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/AtkinsonHyperlegible-Regular.ttf portFontReadable)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/AtkinsonHyperlegible-Bold.ttf portFontReadableBold)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/NotoSans-Medium-pc.ttf portFontNoto)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/NotoSansKR-Medium-pc.otf portFontNotoKr)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/NotoSansSC-Medium-pc.otf portFontNotoSc)
paper_cut_embed(${PAPER_CUT_ASSETS}/fonts/NotoSansTC-Medium-pc.otf portFontNotoTc)
paper_cut_embed(${CMAKE_SOURCE_DIR}/features/paper_cut/icon/encore-512.png portLogo512)
paper_cut_embed(${CMAKE_SOURCE_DIR}/features/paper_cut/icon/encore-64.rgba portIcon64)
paper_cut_embed(${PAPER_CUT_ASSETS}/icon/papercut-512.png portPaperCutIcon512)
paper_cut_embed(${PAPER_CUT_ASSETS}/controllers/gamecontrollerdb.txt portControllerDb)
paper_cut_embed(${PAPER_CUT_ASSETS}/hd/realesr-animevideov3.pcsr portHdWeights)
paper_cut_embed(${PAPER_CUT_ASSETS}/gameplay_mods.txt portGameplayModsList)
# Play as: the motions of Luigi, Peach and Bowser (features/play_as_anims).
paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/luigi_anims.bin portLuigiPack)
paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/peach_anims.bin portPeachPack)
paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/peach_r_anims.bin portPeachRPack)
paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/bowser_anims.bin portBowserPack)
paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/bowser_r_anims.bin portBowserRPack)
paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/friend_anims.bin portFriendsPack)
foreach(partner Goombario Kooper Bombette Parakarry Bow Watt Sushie Lakilester)
  string(TOLOWER ${partner} small)
  paper_cut_embed(${PAPER_CUT_ASSETS}/luigi/pm64_${small}_poses.json portPm64PosesJson${partner})
endforeach()

# The menu's languages, from assets/lang.
file(GLOB_RECURSE PAPER_CUT_LANGUAGES CONFIGURE_DEPENDS ${PAPER_CUT_ASSETS}/lang/*.txt)
# ...and what this game says in words of its own (features/paper_cut/words.cpp)
set(PAPER_CUT_WORDS ${PROJECT_SOURCE_DIR}/features/paper_cut/languages)
file(GLOB PAPER_CUT_WORD_FILES CONFIGURE_DEPENDS ${PAPER_CUT_WORDS}/*.txt)
add_custom_command(OUTPUT ${PAPER_CUT_MADE}/lang_tables_gen.inc
  COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/extern/paper_cut/tools/gen_lang.py --lang ${PAPER_CUT_ASSETS}/lang
          --more ${PAPER_CUT_WORDS}
          --out ${PAPER_CUT_MADE}/lang_tables_gen.inc
  DEPENDS ${PROJECT_SOURCE_DIR}/extern/paper_cut/tools/gen_lang.py ${PAPER_CUT_LANGUAGES} ${PAPER_CUT_WORD_FILES} VERBATIM)
set_source_files_properties(${PAPER_CUT}/settings/tr.cpp PROPERTIES OBJECT_DEPENDS ${PAPER_CUT_MADE}/lang_tables_gen.inc)

# (the mods folder's zip files)
list(APPEND PAPER_CUT_SOURCES ${PAPER_CUT}/mods/zip_read.cpp ${PAPER_CUT}/mods/map_edits.cpp extern/libs/qrcodegen/qrcodegen.c)

# The commit, which tells two builds of a version apart.
add_custom_target(paper_cut_build_id
  COMMAND ${CMAKE_COMMAND} -DSRC=${PROJECT_SOURCE_DIR} -DOUT=${PAPER_CUT_MADE}/build_id.c
          -P ${PROJECT_SOURCE_DIR}/extern/paper_cut/cmake/build_id.cmake
  BYPRODUCTS ${PAPER_CUT_MADE}/build_id.c VERBATIM)
list(APPEND PAPER_CUT_MADE_SOURCES ${PAPER_CUT_MADE}/build_id.c)
set_source_files_properties(${PAPER_CUT_MADE_SOURCES} PROPERTIES GENERATED ON)

add_library(paper_cut OBJECT ${PAPER_CUT_SOURCES} ${PAPER_CUT_MADE_SOURCES})
add_dependencies(paper_cut paper_cut_build_id)
target_compile_features(paper_cut PRIVATE cxx_std_20 c_std_11)
target_include_directories(paper_cut PRIVATE ${PAPER_CUT_MADE} ${PAPER_CUT}/include ${PAPER_CUT}/settings
  ${PAPER_CUT}/settings/features ${PAPER_CUT}/archipelago features/paper_cut/stand_in ${PCE_IMGUI_DIR} extern/SDL/include extern/zstd/lib libs/rl_achievements/include)
# (hd_core.cpp hashes with zstd's own xxhash.h, whose functions are in the zstd target)
set_source_files_properties(${PAPER_CUT}/settings/hd/hd_core.cpp PROPERTIES
  INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/extern/zstd/lib/common)

# The version is this program's. The game's id is this game's own, so that nothing of it meets a GameCube game's in a room,
# on the local network or in a list; its fourth letter says "not Japanese", as Paper Cut asks. VERSION_G8ME01 only chooses
# whose tables the randomizer's names come from.
file(STRINGS ${PROJECT_SOURCE_DIR}/game/include/encore/version.h PAPER_CUT_VERSION REGEX "define PCE_VERSION ")
string(REGEX REPLACE ".*\"(.*)\".*" "\\1" PAPER_CUT_VERSION "${PAPER_CUT_VERSION}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/game/include/encore/version.h)
target_compile_definitions(pce_settings INTERFACE PORT_GAME_ID="NXTE01")
target_compile_definitions(paper_cut PRIVATE TARGET_PC=1 PORT_GAME_TEXT_UTF8=1 VERSION_G8ME01=1 PORT_VERSION="${PAPER_CUT_VERSION}"
  PORT_STATE_DATA= PORT_HOST_DATA=  # (what the GameCube game's save states hold and leave; there are none of that kind here)
  PORT_HAVE_ZSTD=1 _USE_MATH_DEFINES=1 PORT_GAMEBANANA_ID=19143 $<$<COMPILE_LANGUAGE:C>:TTYD_BACKEND_AURORA=1>)
# The Discord status: this game's own application there.
set_source_files_properties(${PAPER_CUT}/settings/features/discord.cpp PROPERTIES
  COMPILE_DEFINITIONS "PORT_DISCORD_APP_ID=\"1587988407806722283\";PORT_DISCORD_NAME=\"Paper Cut Encore\"")
# RecompLauncher's achievements: this game's name in its catalogue.
set_source_files_properties(${PAPER_CUT}/src/common/recomp_ach_pc.c PROPERTIES
  COMPILE_DEFINITIONS "PORT_RECOMP_GAME=\"paper-cut-encore\"")
# Newer versions: this game's releases, packages and program, and what lies beside the program and is the player's. Each kind of
# Mac has a package of its own.
if(PCE_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  set(PCE_UPDATE_MAC arm64)
else()
  set(PCE_UPDATE_MAC x64)
endif()
set_source_files_properties(${PAPER_CUT}/settings/features/update_check.cpp PROPERTIES
  COMPILE_DEFINITIONS "PORT_UPDATE_REPOSITORY=\"LLCOOLT/paper-cut-encore\"")
set_source_files_properties(${PAPER_CUT}/settings/features/update_install.cpp PROPERTIES
  COMPILE_DEFINITIONS "PORT_UPDATE_PACKAGE=\"paper-cut-encore\";PORT_UPDATE_PROGRAM=\"$<IF:$<PLATFORM_ID:Windows>,Paper Cut Encore,paper-cut-encore>\";PORT_UPDATE_KEEPS=\"data/save/mods\";PORT_UPDATE_MAC=\"${PCE_UPDATE_MAC}\"")
# Its own entry in Steam: Paper Cut's stays.
# A build for trying out says so in its reports (game/include/encore/version.h): -DPCE_VERSION_SUFFIX=-test1
set(PCE_VERSION_SUFFIX "" CACHE STRING "What stands behind the version in reports")
set_source_files_properties(features/paper_cut/platform.cpp features/paper_cut/flight.cpp features/paper_cut/whats_new.cpp PROPERTIES
  COMPILE_DEFINITIONS "PCE_VERSION_SUFFIX=\"${PCE_VERSION_SUFFIX}\"")
set_source_files_properties(${PAPER_CUT}/settings/features/steam_shortcut.cpp PROPERTIES COMPILE_DEFINITIONS "PORT_STEAM_NAME=\"Paper Cut Encore\"")
target_compile_definitions(paper_cut PRIVATE PORT_CLOUD_SYNC=1)  # saves through a folder that a cloud's program keeps
if(WIN32)
  # Two shared files use the C library's functions without naming its header, which for ARM64 no other header brings along.
  set_source_files_properties(${PAPER_CUT}/settings/features/steam_shortcut.cpp ${PROJECT_SOURCE_DIR}/extern/core/src/online/relay_socket.cpp
    PROPERTIES COMPILE_OPTIONS "-include;stdlib.h")
  # A key's name on the player's keyboard comes from Windows itself (host/src/hotkeys.cpp): the game's window is not one of SDL's.
  set_source_files_properties(${PAPER_CUT}/settings/key_layout.cpp PROPERTIES COMPILE_DEFINITIONS "SDL_GetKeyFromScancode=pce_GetLetterAtPlace")
  target_compile_definitions(paper_cut PRIVATE _WIN32_WINNT=0x0A00 NOMINMAX _CRT_SECURE_NO_WARNINGS=1)
  # Windows has no zlib of its own. tools/link.py takes the archive.
  set(ZLIB_COMPAT ON CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(WITH_GTEST OFF CACHE BOOL "" FORCE)
  set(WITH_GZFILEOP OFF CACHE BOOL "" FORCE)
  add_subdirectory(${PROJECT_SOURCE_DIR}/extern/zlib-ng ${CMAKE_BINARY_DIR}/zlib-ng EXCLUDE_FROM_ALL)
  add_dependencies(paper_cut zlib-ng)
  target_include_directories(paper_cut PRIVATE ${CMAKE_BINARY_DIR}/zlib-ng extern/zlib-ng)
endif()
# Online rooms: the link to the relay and what seals it need TLS (src/common/online_ws_pc.c, online_seal_pc.c, friends_core_pc.c).
# Without PORT_ONLINE_WS these are empty: a room shows a code, and nobody can ever come in. The same release of Mbed TLS as Paper
# Cut's, as files of this target, so that every platform links it with no library of its own.
file(GLOB PAPER_CUT_TLS_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/extern/mbedtls/library/*.c)
target_sources(paper_cut PRIVATE ${PAPER_CUT_TLS_SOURCES})
target_include_directories(paper_cut PRIVATE extern/mbedtls/include)
set_source_files_properties(${PAPER_CUT_TLS_SOURCES} PROPERTIES INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/extern/mbedtls/library)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND PCE_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  # (the system's elf.h, where the C library has these names from, is hidden behind the game's, sdk/include/elf.h)
  set_source_files_properties(${PROJECT_SOURCE_DIR}/extern/mbedtls/library/aesce.c PROPERTIES COMPILE_OPTIONS "-include;linux/auxvec.h")
endif()
target_compile_definitions(paper_cut PRIVATE PORT_ONLINE_WS=1)
# The direct way between two games of a room (src/common/online_ice_pc.c): libjuice as it is, but for agent.c, which is Paper Cut's with
# a relay-only mode that keeps a player's address from the others (extern/libjuice/paper_cut/README.md). The same release as Paper Cut's.
set(PAPER_CUT_JUICE ${PROJECT_SOURCE_DIR}/extern/libjuice)
set(PAPER_CUT_JUICE_SOURCES ${PAPER_CUT_JUICE}/paper_cut/agent.c)
foreach(name addr agent crc32 const_time conn conn_poll conn_thread conn_mux base64 hash hmac ice juice log random server stun timestamp tcp turn udp)
  if(NOT name STREQUAL "agent")
    list(APPEND PAPER_CUT_JUICE_SOURCES ${PAPER_CUT_JUICE}/src/${name}.c)
  endif()
endforeach()
target_sources(paper_cut PRIVATE ${PAPER_CUT_JUICE_SOURCES})
set_source_files_properties(${PAPER_CUT_JUICE_SOURCES} PROPERTIES
  INCLUDE_DIRECTORIES "${PAPER_CUT_JUICE}/include;${PAPER_CUT_JUICE}/paper_cut;${PAPER_CUT_JUICE}/include/juice;${PAPER_CUT_JUICE}/src"
  COMPILE_DEFINITIONS "JUICE_EXPORTS;USE_NETTLE=0;NO_SERVER;$<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN>" COMPILE_OPTIONS "-w")
target_include_directories(paper_cut PRIVATE extern/libjuice/include extern/libjuice/paper_cut)
target_compile_definitions(paper_cut PRIVATE PORT_DIRECT=1 JUICE_STATIC=1)
target_link_libraries(paper_cut PUBLIC pce_settings)
set_property(TARGET paper_cut PROPERTY POSITION_INDEPENDENT_CODE ON)
