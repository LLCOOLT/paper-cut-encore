// The puni maps' globals and tables.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "wld/fld/map/mri.h"

namespace mri {

namespace {

// The pictures of each motion, ended by the marker that loops or holds.
const u32 s_Motion0[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion1[] = {20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion2[] = {52, 53, 54, 55, 56, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion3[] = {57, 58, 59, 60, 61, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion4[] = {62, 63, 64, 65, 66, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion5[] = {67, 68, 69, 70, 71, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion6[] = {72, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion7[] = {73, 74, 75, 76, 77, 78, 79, 80, 81, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion8[] = {82, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion9[] = {83, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion10[] = {40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion11[] = {84, 85, 86, 87, 88, 89, 90, 91, 92, 93, mri::PuniSystem::MOTION_END_HOLD};
const u32 s_Motion12[] = {94, 95, 96, 97, 98, 99, 100, 101, 102, 103, mri::PuniSystem::MOTION_END_HOLD};
const u32 s_Motion13[] = {104, 105, 106, 107, mri::PuniSystem::MOTION_END_HOLD};
const u32 s_Motion14[] = {108, 109, 110, 111, mri::PuniSystem::MOTION_END_HOLD};
const u32 s_Motion15[] = {84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion16[] = {108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion17[] = {108, 110, 112, 114, 116, 118, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion18[] = {120, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion19[] = {121, 122, 123, 124, 125, 126, 127, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion20[] = {128, mri::PuniSystem::MOTION_END_LOOP};
const u32 s_Motion21[] = {129, mri::PuniSystem::MOTION_END_LOOP};

}  // namespace

extern const u32* const g_PuniMotions[PuniSystem::MOTION_COUNT] = {
    s_Motion0, s_Motion1, s_Motion2, s_Motion3, s_Motion4, s_Motion5, s_Motion6, s_Motion7, s_Motion8, s_Motion9,
    s_Motion10, s_Motion11, s_Motion12, s_Motion13, s_Motion14,
};
extern const u32* const g_TogeMotions[PuniSystem::MOTION_COUNT] = {
    s_Motion15, s_Motion15, s_Motion16, s_Motion16, s_Motion17, s_Motion17, s_Motion18, s_Motion19, s_Motion20,
    s_Motion21, s_Motion15, s_Motion15, s_Motion15, s_Motion15, s_Motion15,
};

PuniMotionFrame* g_PuniMotionFrames;
f32 g_PuniRetraceCount;
bool g_PuniDispInfoFreeze;
SwitchWork* g_SwitchWork;

// The mazes, row by row (mri_puni.cpp declares them without a length).
extern const u16 g_PuniMaze06[] = {
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0x0000, 0x0000, 0x0000, 0xffff, 0x0000, 0x0000, 0x0000, 0xffff, 0x0000, 0x0000, 0x0000, 0xffff, 0xffff, 0x0000,
    0xffff, 0x0000, 0xffff, 0x0000, 0xffff, 0x0000, 0xffff, 0x0000, 0xffff, 0x0000, 0xffff, 0xffff, 0x0000, 0xffff,
    0x0000, 0x0000, 0x0000, 0xffff, 0x0000, 0x0000, 0x0000, 0xffff, 0x0000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
};
extern const u16 g_PuniMaze09Wall[] = {
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x2000, 0x2000, 0x0000, 0x2000, 0x2000, 0xffff,
    0xffff, 0x2000, 0x0000, 0x0000, 0x0000, 0x2000, 0xffff, 0xffff, 0x2000, 0x0000, 0x0000, 0x0000, 0x2000, 0xffff,
    0xffff, 0x2000, 0x0000, 0x0000, 0x0000, 0x1000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
};
extern const u16 g_PuniMaze09[] = {
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x2000, 0x2000, 0x2000, 0x2000, 0x2000, 0xffff,
    0xffff, 0x2000, 0x0000, 0x0000, 0x0000, 0x2000, 0xffff, 0xffff, 0x2000, 0x0000, 0x0000, 0x0000, 0x2000, 0xffff,
    0xffff, 0x2000, 0x0000, 0x0000, 0x0000, 0x1000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
};
extern const u16 g_PuniMaze16[] = {
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x2000, 0xffff,
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x2000, 0xffff, 0xffff, 0x2000, 0xffff, 0xffff, 0xffff, 0xffff,
    0xffff, 0xffff, 0xffff, 0x2000, 0xffff, 0xffff, 0x2000, 0x0300, 0x0300, 0x0300, 0x0300, 0x0300, 0x0300, 0x0300,
    0x2000, 0xffff, 0xffff, 0x2000, 0x1000, 0x1000, 0x1000, 0x1000, 0x1000, 0x1000, 0x1000, 0x2000, 0xffff, 0xffff,
    0x2000, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x2000, 0xffff, 0xffff, 0x2000, 0xffff, 0xffff,
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x2000, 0xffff, 0xffff, 0x2000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0xffff, 0xffff, 0x2000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0xffff,
};
extern const u16 g_PuniMaze17[] = {
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x0300, 0x0000, 0x0300, 0xffff, 0xffff, 0x0300, 0xffff, 0x0300,
    0xffff, 0xffff, 0x0000, 0x0000, 0x0000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
};

}  // namespace mri
