# The library that tells RecompLauncher about achievements (libs/rl_achievements, version 1.2.0 of
# github.com/elripalda/RecompAchievements, its licence beside it), for extern/paper_cut/src/common/recomp_ach_pc.c. To be included after
# the target "game". Its part for RetroAchievements is off (RL_ACH_WITH_RA is not defined), so it opens no connection but
# the launcher's own on this computer.
set(_rl ${PROJECT_SOURCE_DIR}/libs/rl_achievements)
file(GLOB _rl_sources CONFIGURE_DEPENDS ${_rl}/src/*.c ${_rl}/third_party/cjson/*.c
  ${_rl}/third_party/rcheevos/src/runtime/*.c ${_rl}/third_party/rcheevos/src/util/*.c)
add_library(recomp_achievements OBJECT ${_rl_sources})
target_include_directories(recomp_achievements PRIVATE ${_rl}/include ${_rl}/third_party/cjson
  ${_rl}/third_party/rcheevos/include ${_rl}/third_party/rcheevos/src)
target_compile_definitions(recomp_achievements PRIVATE RC_DISABLE_LUA)
target_compile_options(recomp_achievements PRIVATE -w)
add_dependencies(objects recomp_achievements)
