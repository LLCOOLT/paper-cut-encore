// Says what is seen in the scenes of the story: a sentence or two for each, in the port's own words, at a step of the story in
// the room where it plays. The steps and rooms are those of the GameCube version, which this version's scripts go by too, but
// for its beginning.
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "framework/package.h"
#include "message_pages/message_pages.h"
#include "mov/manager.h"
#include "paper_cut/comfort_setting.h"
#include "port/qol.h"
#include "port/tr.h"
#include "port/troubles_more.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "speech.h"
#include "story_events/story_events.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"

namespace {

struct Scene {
    s32 first, last;  // it plays while the story is at one of these steps
    const char* map;
    s32 chapter;  // the one whose title is shown in it, 0: none
    const char* label;
};
const Scene s_Scenes[] = {
    // (this version tells the legend in a film before the title, and a new file begins at Mario's house)
    {0, 0, "dmo_00", 0, "SPEECH_SCENE_001"},  // STG0_00
    {0, 0, "dmo_00", 0, "SPEECH_SCENE_002"},  // STG0_01
    {0, 1, "aaa_00", 0, "SPEECH_SCENE_003"},  // STG0_02
    {0, 2, "sys_01", 0, "SPEECH_SCENE_004"},  // STG0_03
    {2, 2, "gor_00", 0, "SPEECH_SCENE_005"},  // STG0_03
    {3, 3, "gor_00", 0, "SPEECH_SCENE_006"},  // STG0_04
    {4, 4, "gor_00", 0, "SPEECH_SCENE_007"},  // STG0_05
    {5, 5, "gor_00", 0, "SPEECH_SCENE_008"},  // STG0_06
    {6, 6, "gor_01", 0, "SPEECH_SCENE_009"},  // STG0_07
    {8, 8, "gor_02", 0, "SPEECH_SCENE_010"},  // STG0_09
    {14, 14, "tik_19", 0, "SPEECH_SCENE_011"},  // STG0_12_02
    {15, 15, "tik_05", 0, "SPEECH_SCENE_012"},  // STG0_13
    {17, 17, "tik_05", 0, "SPEECH_SCENE_013"},  // STG0_15
    {18, 18, "gor_02", 0, "SPEECH_SCENE_014"},  // STG0_16
    {20, 20, "tik_02", 0, "SPEECH_SCENE_015"},  // STG0_19
    {20, 22, "sys_01", 1, "SPEECH_SCENE_016"},  // STG1_00
    {23, 23, "hei_00", 0, "SPEECH_SCENE_017"},  // STG1_00_01
    {25, 25, "nok_00", 0, "SPEECH_SCENE_018"},  // STG1_01a
    {26, 26, "nok_01", 0, "SPEECH_SCENE_019"},  // STG1_02
    {32, 32, "hei_01", 0, "SPEECH_SCENE_020"},  // STG1_07
    {33, 33, "hei_00", 0, "SPEECH_SCENE_021"},  // STG1_08
    {34, 34, "gon_01", 0, "SPEECH_SCENE_022"},  // STG1_09
    {39, 39, "gon_04", 0, "SPEECH_SCENE_023"},  // STG1_12
    {40, 40, "gon_04", 0, "SPEECH_SCENE_024"},  // STG1_12_01
    {41, 41, "gon_04", 0, "SPEECH_SCENE_025"},  // STG1_12_02
    {44, 44, "gon_06", 0, "SPEECH_SCENE_026"},  // STG1_13_01_01
    {45, 45, "gon_03", 0, "SPEECH_SCENE_024"},  // STG1_13_02
    {46, 46, "gon_05", 0, "SPEECH_SCENE_025"},  // STG1_13_03
    {47, 47, "gon_04", 0, "SPEECH_SCENE_023"},  // STG1_14
    {50, 50, "gon_12", 0, "SPEECH_SCENE_027"},  // STG1_15
    {50, 50, "gon_12", 0, "SPEECH_SCENE_024"},  // STG1_15_01
    {51, 51, "gon_08", 0, "SPEECH_SCENE_025"},  // STG1_15_02
    {52, 52, "gon_05", 0, "SPEECH_SCENE_024"},  // STG1_15_03
    {53, 53, "gon_05", 0, "SPEECH_SCENE_025"},  // STG1_15_04
    {54, 54, "gon_11", 0, "SPEECH_SCENE_028"},  // STG1_16
    {55, 55, "gon_11", 0, "SPEECH_SCENE_029"},  // STG1_17
    {57, 57, "aji_10", 0, "SPEECH_SCENE_030"},  // STG1_18
    {57, 57, "aji_16", 0, "SPEECH_SCENE_031"},  // STG1_18_01
    {58, 58, "aji_17", 0, "SPEECH_SCENE_032"},  // STG1_19
    {60, 60, "kpa_00", 0, "SPEECH_SCENE_033"},  // STG1_19_01
    {61, 61, "kpa_01", 0, "SPEECH_SCENE_034"},  // STG1_19_02
    {61, 61, "nok_01", 0, "SPEECH_SCENE_035"},  // STG1_20
    {63, 63, "tik_05", 0, "SPEECH_SCENE_036"},  // STG1_30
    {64, 64, "gor_02", 0, "SPEECH_SCENE_037"},  // STG1_31
    {68, 70, "sys_01", 2, "SPEECH_SCENE_016"},  // STG2_00
    {71, 71, "win_00", 0, "SPEECH_SCENE_038"},  // STG2_01
    {73, 73, "mri_00", 0, "SPEECH_SCENE_039"},  // STG2_03
    {80, 80, "win_04", 0, "SPEECH_SCENE_040"},  // STG2_05
    {83, 83, "win_00", 0, "SPEECH_SCENE_041"},  // STG2_06
    {84, 84, "win_00", 0, "SPEECH_SCENE_042"},  // STG2_07
    {85, 85, "win_00", 0, "SPEECH_SCENE_043"},  // STG2_08
    {86, 86, "win_04", 0, "SPEECH_SCENE_044"},  // STG2_09
    {87, 87, "mri_00", 0, "SPEECH_SCENE_045"},  // STG2_10
    {88, 88, "mri_01", 0, "SPEECH_SCENE_046"},  // STG2_11
    {91, 91, "mri_03", 0, "SPEECH_SCENE_047"},  // STG2_12_02
    {108, 108, "mri_14", 0, "SPEECH_SCENE_048"},  // STG2_23
    {110, 110, "mri_01", 0, "SPEECH_SCENE_049"},  // STG2_24
    {111, 111, "mri_01", 0, "SPEECH_SCENE_050"},  // STG2_25
    {112, 112, "aji_16", 0, "SPEECH_SCENE_051"},  // STG2_25_01
    {113, 113, "aji_17", 0, "SPEECH_SCENE_052"},  // STG2_25_02
    {114, 114, "hei_00", 0, "SPEECH_SCENE_053"},  // STG2_25_03
    {115, 115, "kpa_02", 0, "SPEECH_SCENE_054"},  // STG2_25_04
    {116, 116, "nok_00", 0, "SPEECH_SCENE_055"},  // STG2_25_05
    {119, 119, "tik_05", 0, "SPEECH_SCENE_056"},  // STG2_40
    {120, 120, "gor_02", 0, "SPEECH_SCENE_057"},  // STG2_41
    {125, 125, "gor_04", 0, "SPEECH_SCENE_058"},  // STG2_47
    {127, 127, "tou_20", 0, "SPEECH_SCENE_059"},  // STG3_00
    {128, 128, "tou_03", 0, "SPEECH_SCENE_060"},  // STG3_01
    {129, 129, "tou_05", 0, "SPEECH_SCENE_061"},  // STG3_03
    {130, 130, "tou_05", 0, "SPEECH_SCENE_062"},  // STG3_04
    {132, 132, "tou_10", 0, "SPEECH_SCENE_063"},  // STG3_05
    {132, 132, "tou_03", 0, "SPEECH_SCENE_064"},  // STG3_06
    {133, 133, "tou_10", 0, "SPEECH_SCENE_065"},  // STG3_07
    {134, 134, "tou_01", 0, "SPEECH_SCENE_066"},  // STG3_10
    {135, 135, "tou_01", 0, "SPEECH_SCENE_067"},  // STG3_11
    {137, 137, "tou_01", 0, "SPEECH_SCENE_068"},  // STG3_12
    {137, 137, "tou_08", 0, "SPEECH_SCENE_069"},  // STG3_20
    {139, 139, "tou_01", 0, "SPEECH_SCENE_070"},  // STG3_20_01
    {140, 140, "tou_04", 0, "SPEECH_SCENE_071"},  // STG3_20_02
    {141, 141, "tou_10", 0, "SPEECH_SCENE_072"},  // STG3_20_03
    {142, 142, "tou_10", 0, "SPEECH_SCENE_073"},  // STG3_20_04
    {143, 143, "tou_08", 0, "SPEECH_SCENE_074"},  // STG3_20_05
    {144, 144, "tou_04", 0, "SPEECH_SCENE_075"},  // STG3_20_06
    {145, 145, "tou_01", 0, "SPEECH_SCENE_024"},  // STG3_20_07
    {146, 146, "tou_04", 0, "SPEECH_SCENE_025"},  // STG3_20_07_00
    {147, 147, "tou_06", 0, "SPEECH_SCENE_076"},  // STG3_20_08
    {148, 148, "tou_06", 0, "SPEECH_SCENE_077"},  // STG3_20_09
    {149, 149, "tou_06", 0, "SPEECH_SCENE_078"},  // STG3_20_10
    {150, 150, "tou_06", 0, "SPEECH_SCENE_079"},  // STG3_20_11
    {151, 151, "tou_05", 0, "SPEECH_SCENE_080"},  // STG3_20_12
    {152, 152, "tou_08", 0, "SPEECH_SCENE_081"},  // STG3_20_13
    {154, 154, "tou_02", 0, "SPEECH_SCENE_082"},  // STG3_20_14
    {154, 154, "tou_06", 0, "SPEECH_SCENE_025"},  // STG3_20_15
    {155, 155, "tou_12", 0, "SPEECH_SCENE_083"},  // STG3_20_16
    {156, 156, "tou_08", 0, "SPEECH_SCENE_084"},  // STG3_21
    {158, 158, "tou_08", 0, "SPEECH_SCENE_085"},  // STG3_30
    {157, 157, "tou_07", 0, "SPEECH_SCENE_086"},  // STG3_30
    {159, 159, "tou_13", 0, "SPEECH_SCENE_087"},  // STG3_30_02
    {160, 160, "tou_13", 0, "SPEECH_SCENE_088"},  // STG3_30_03
    {163, 163, "tou_03", 0, "SPEECH_SCENE_089"},  // STG3_32
    {165, 165, "aji_10", 0, "SPEECH_SCENE_090"},  // STG3_33
    {166, 166, "aji_09", 0, "SPEECH_SCENE_091"},  // STG3_33_02
    {167, 167, "aji_10", 0, "SPEECH_SCENE_092"},  // STG3_33_03
    {169, 169, "mri_01", 0, "SPEECH_SCENE_093"},  // STG3_33_05
    {173, 173, "tik_05", 0, "SPEECH_SCENE_094"},  // STG3_50
    {174, 174, "gor_02", 0, "SPEECH_SCENE_095"},  // STG3_51
    {175, 177, "sys_01", 4, "SPEECH_SCENE_016"},  // STG4_00
    {179, 179, "usu_00", 0, "SPEECH_SCENE_096"},  // STG4_01
    {181, 181, "usu_01", 0, "SPEECH_SCENE_097"},  // STG4_02_02
    {183, 183, "gra_02", 0, "SPEECH_SCENE_024"},  // STG4_03
    {184, 184, "usu_01", 0, "SPEECH_SCENE_025"},  // STG4_04
    {182, 182, "usu_01", 0, "SPEECH_SCENE_098"},  // STG4_02_03
    {186, 186, "usu_01", 0, "SPEECH_SCENE_099"},  // STG4_04_01
    {187, 187, "gra_02", 0, "SPEECH_SCENE_100"},  // STG4_05
    {188, 188, "gra_04", 0, "SPEECH_SCENE_101"},  // STG4_06
    {189, 189, "gra_05", 0, "SPEECH_SCENE_102"},  // STG4_06_01
    {190, 190, "gra_05", 0, "SPEECH_SCENE_103"},  // STG4_06_02
    {191, 191, "gra_05", 0, "SPEECH_SCENE_104"},  // STG4_07
    {192, 192, "gra_06", 0, "SPEECH_SCENE_105"},  // STG4_08
    {193, 193, "jin_00", 0, "SPEECH_SCENE_106"},  // STG4_09
    {194, 194, "jin_00", 0, "SPEECH_SCENE_107"},  // STG4_09_01
    {195, 195, "jin_07", 0, "SPEECH_SCENE_108"},  // STG4_09_02
    {196, 196, "jin_00", 0, "SPEECH_SCENE_109"},  // STG4_09_03
    {197, 197, "jin_00", 0, "SPEECH_SCENE_024"},  // STG4_09_04
    {198, 198, "jin_00", 0, "SPEECH_SCENE_025"},  // STG4_09_05
    {199, 199, "jin_04", 0, "SPEECH_SCENE_110"},  // STG4_10
    {200, 200, "jin_04", 0, "SPEECH_SCENE_111"},  // STG4_10_02
    {203, 203, "usu_00", 0, "SPEECH_SCENE_112"},  // STG4_12
    {205, 205, "usu_00", 0, "SPEECH_SCENE_113"},  // STG4_13
    {202, 202, "gra_00", 0, "SPEECH_SCENE_114"},  // STG4_11_02
    {207, 207, "jin_11", 0, "SPEECH_SCENE_115"},  // STG4_13_03
    {209, 209, "gra_00", 0, "SPEECH_SCENE_116"},  // STG4_14
    {210, 210, "jin_04", 0, "SPEECH_SCENE_117"},  // STG4_15
    {211, 211, "jin_04", 0, "SPEECH_SCENE_118"},  // STG4_15_02
    {214, 214, "aji_17", 0, "SPEECH_SCENE_119"},  // STG4_15_05
    {217, 217, "kpa_03", 0, "SPEECH_SCENE_120"},  // STG4_15_07
    {220, 220, "tik_05", 0, "SPEECH_SCENE_121"},  // STG4_30
    {221, 221, "gor_02", 0, "SPEECH_SCENE_122"},  // STG4_31
    {224, 224, "gor_02", 0, "SPEECH_SCENE_123"},  // STG4_34
    {228, 228, "gor_00", 0, "SPEECH_SCENE_124"},  // STG4_END
    {227, 229, "sys_01", 5, "SPEECH_SCENE_016"},  // STG5_00
    {230, 230, "muj_20", 0, "SPEECH_SCENE_125"},  // STG5_10
    {231, 231, "muj_00", 0, "SPEECH_SCENE_126"},  // STG5_11
    {238, 238, "muj_05", 0, "SPEECH_SCENE_127"},  // STG5_18_01
    {232, 232, "muj_01", 0, "SPEECH_SCENE_128"},  // STG5_12
    {235, 235, "muj_03", 0, "SPEECH_SCENE_129"},  // STG5_15
    {241, 241, "muj_05", 0, "SPEECH_SCENE_130"},  // STG5_19
    {242, 242, "dou_00", 0, "SPEECH_SCENE_131"},  // STG5_19_01
    {243, 243, "dou_01", 0, "SPEECH_SCENE_132"},  // STG5_19_02
    {244, 244, "dou_02", 0, "SPEECH_SCENE_133"},  // STG5_19_02
    {244, 244, "dou_05", 0, "SPEECH_SCENE_134"},  // STG5_20
    {246, 246, "dou_04", 0, "SPEECH_SCENE_024"},  // STG5_21
    {246, 246, "dou_10", 0, "SPEECH_SCENE_135"},  // STG5_21
    {246, 246, "dou_09", 0, "SPEECH_SCENE_136"},  // STG5_21
    {245, 245, "dou_07", 0, "SPEECH_SCENE_137"},  // STG5_21
    {247, 247, "dou_03", 0, "SPEECH_SCENE_138"},  // STG5_22
    {248, 248, "dou_10", 0, "SPEECH_SCENE_139"},  // STG5_29
    {250, 250, "muj_10", 0, "SPEECH_SCENE_140"},  // STG5_31
    {251, 251, "muj_11", 0, "SPEECH_SCENE_141"},  // STG5_32
    {254, 254, "dou_11", 0, "SPEECH_SCENE_142"},  // STG5_35
    {255, 255, "dou_11", 0, "SPEECH_SCENE_143"},  // STG5_36
    {252, 252, "muj_12", 0, "SPEECH_SCENE_144"},  // STG5_33
    {256, 256, "muj_00", 0, "SPEECH_SCENE_145"},  // STG5_40
    {259, 259, "muj_00", 0, "SPEECH_SCENE_146"},  // STG5_42
    {262, 262, "aji_06", 0, "SPEECH_SCENE_147"},  // STG5_45
    {263, 263, "aji_11", 0, "SPEECH_SCENE_148"},  // STG5_46
    {265, 265, "usu_00", 0, "SPEECH_SCENE_149"},  // STG5_48
    {267, 267, "muj_00", 0, "SPEECH_SCENE_150"},  // STG5_58
    {271, 271, "gor_02", 0, "SPEECH_SCENE_151"},  // STG5_61
    {280, 280, "gor_04", 0, "SPEECH_SCENE_152"},  // STG5_66
    {279, 281, "sys_01", 6, "SPEECH_SCENE_016"},  // STG6_00
    {282, 282, "rsh_04", 0, "SPEECH_SCENE_153"},  // STG6_01
    {283, 283, "rsh_03", 0, "SPEECH_SCENE_154"},  // STG6_02
    {284, 284, "rsh_03", 0, "SPEECH_SCENE_155"},  // STG6_03
    {285, 285, "rsh_02", 0, "SPEECH_SCENE_156"},  // STG6_04
    {286, 286, "rsh_02", 0, "SPEECH_SCENE_157"},  // STG6_05
    {287, 287, "rsh_04", 0, "SPEECH_SCENE_158"},  // STG6_06
    {288, 288, "rsh_04", 0, "SPEECH_SCENE_159"},  // STG6_07
    {290, 290, "rsh_04", 0, "SPEECH_SCENE_160"},  // STG6_09
    {291, 291, "rsh_04", 0, "SPEECH_SCENE_161"},  // STG6_10
    {292, 292, "rsh_00", 0, "SPEECH_SCENE_162"},  // STG6_11
    {293, 293, "rsh_04", 0, "SPEECH_SCENE_163"},  // STG6_12
    {296, 296, "rsh_02", 0, "SPEECH_SCENE_164"},  // STG6_14
    {296, 296, "rsh_02", 0, "SPEECH_SCENE_165"},  // STG6_15
    {297, 297, "rsh_04", 0, "SPEECH_SCENE_166"},  // STG6_16
    {298, 298, "rsh_05", 0, "SPEECH_SCENE_167"},  // STG6_17
    {299, 299, "rsh_02", 0, "SPEECH_SCENE_168"},  // STG6_18
    {300, 300, "rsh_04", 0, "SPEECH_SCENE_169"},  // STG6_19
    {301, 301, "rsh_02", 0, "SPEECH_SCENE_170"},  // STG6_20
    {302, 302, "rsh_02", 0, "SPEECH_SCENE_171"},  // STG6_21
    {303, 303, "rsh_04", 0, "SPEECH_SCENE_172"},  // STG6_22
    {304, 304, "rsh_01", 0, "SPEECH_SCENE_173"},  // STG6_23
    {305, 305, "rsh_04", 0, "SPEECH_SCENE_174"},  // STG6_24
    {307, 307, "rsh_02", 0, "SPEECH_SCENE_175"},  // STG6_25
    {308, 308, "rsh_02", 0, "SPEECH_SCENE_176"},  // STG6_26
    {309, 309, "hom_00", 0, "SPEECH_SCENE_177"},  // STG6_27
    {310, 310, "hom_00", 0, "SPEECH_SCENE_024"},  // STG6_28
    {311, 311, "hom_00", 0, "SPEECH_SCENE_025"},  // STG6_29
    {312, 312, "eki_01", 0, "SPEECH_SCENE_023"},  // STG6_30
    {313, 313, "eki_02", 0, "SPEECH_SCENE_024"},  // STG6_31
    {314, 314, "eki_01", 0, "SPEECH_SCENE_025"},  // STG6_32
    {315, 315, "eki_03", 0, "SPEECH_SCENE_178"},  // STG6_33
    {317, 317, "eki_06", 0, "SPEECH_SCENE_023"},  // STG6_35
    {318, 318, "eki_05", 0, "SPEECH_SCENE_179"},  // STG6_36
    {319, 319, "eki_05", 0, "SPEECH_SCENE_024"},  // STG6_37
    {321, 321, "eki_00", 0, "SPEECH_SCENE_180"},  // STG6_38
    {321, 321, "eki_00", 0, "SPEECH_SCENE_181"},  // STG6_39
    {323, 323, "eki_00", 0, "SPEECH_SCENE_023"},  // STG6_41
    {324, 324, "eki_00", 0, "SPEECH_SCENE_182"},  // STG6_42
    {325, 325, "hom_00", 0, "SPEECH_SCENE_183"},  // STG6_43
    {326, 326, "rsh_02", 0, "SPEECH_SCENE_184"},  // STG6_44
    {327, 327, "rsh_02", 0, "SPEECH_SCENE_185"},  // STG6_45
    {328, 328, "rsh_00", 0, "SPEECH_SCENE_186"},  // STG6_46
    {329, 329, "rsh_05", 0, "SPEECH_SCENE_187"},  // STG6_47_00
    {331, 331, "rsh_06", 0, "SPEECH_SCENE_188"},  // STG6_48
    {334, 334, "rsh_01", 0, "SPEECH_SCENE_189"},  // STG6_49
    {335, 335, "pik_02", 0, "SPEECH_SCENE_190"},  // STG6_51
    {340, 340, "aji_17", 0, "SPEECH_SCENE_191"},  // STG6_55_01
    {343, 343, "kpa_05", 0, "SPEECH_SCENE_120"},  // STG6_55_03
    {346, 346, "tik_05", 0, "SPEECH_SCENE_192"},  // STG6_70
    {347, 347, "gor_02", 0, "SPEECH_SCENE_193"},  // STG6_71
    {349, 351, "sys_01", 7, "SPEECH_SCENE_016"},  // STG7_00
    {352, 352, "bom_01", 0, "SPEECH_SCENE_194"},  // STG7_01
    {353, 353, "bom_02", 0, "SPEECH_SCENE_195"},  // STG7_02
    {356, 356, "bom_01", 0, "SPEECH_SCENE_196"},  // STG7_04
    {357, 357, "moo_00", 0, "SPEECH_SCENE_197"},  // STG7_06
    {358, 358, "moo_02", 0, "SPEECH_SCENE_198"},  // STG7_07
    {359, 359, "aji_19", 0, "SPEECH_SCENE_199"},  // STG7_07_01
    {360, 360, "aji_00", 0, "SPEECH_SCENE_200"},  // STG7_08
    {361, 361, "aji_02", 0, "SPEECH_SCENE_201"},  // STG7_09
    {362, 362, "aji_01", 0, "SPEECH_SCENE_202"},  // STG7_10
    {363, 363, "aji_09", 0, "SPEECH_SCENE_203"},  // STG7_11
    {364, 364, "aji_01", 0, "SPEECH_SCENE_204"},  // STG7_12
    {365, 365, "aji_04", 0, "SPEECH_SCENE_205"},  // STG7_13
    {366, 366, "aji_04", 0, "SPEECH_SCENE_024"},  // STG7_14
    {368, 368, "aji_18", 0, "SPEECH_SCENE_206"},  // STG7_16
    {369, 369, "aji_13", 0, "SPEECH_SCENE_207"},  // STG7_17
    {370, 370, "aji_13", 0, "SPEECH_SCENE_208"},  // STG7_18
    {371, 371, "aji_13", 0, "SPEECH_SCENE_209"},  // STG7_19
    {372, 372, "aji_14", 0, "SPEECH_SCENE_210"},  // STG7_20
    {373, 373, "pik_01", 0, "SPEECH_SCENE_211"},  // STG7_25_00
    {376, 376, "aji_18", 0, "SPEECH_SCENE_212"},  // STG7_25
    {377, 377, "aji_07", 0, "SPEECH_SCENE_213"},  // STG7_26
    {377, 377, "tik_00", 0, "SPEECH_SCENE_214"},  // STG7_50
    {378, 378, "tik_05", 0, "SPEECH_SCENE_215"},  // STG7_51
    {379, 379, "tik_05", 0, "SPEECH_SCENE_216"},  // STG7_52
    {379, 381, "sys_01", 8, "SPEECH_SCENE_217"},  // STG8_00
    {382, 382, "las_05", 0, "SPEECH_SCENE_218"},  // STG8_01
    {383, 383, "las_05", 0, "SPEECH_SCENE_024"},  // STG8_01_01
    {384, 384, "las_05", 0, "SPEECH_SCENE_025"},  // STG8_01_02
    {385, 385, "las_08", 0, "SPEECH_SCENE_219"},  // STG8_02
    {386, 386, "las_09", 0, "SPEECH_SCENE_220"},  // STG8_03
    {387, 387, "las_26", 0, "SPEECH_SCENE_221"},  // STG8_04
    {388, 388, "las_10", 0, "SPEECH_SCENE_222"},  // STG8_05
    {389, 389, "las_10", 0, "SPEECH_SCENE_223"},  // STG8_06
    {390, 390, "las_09", 0, "SPEECH_SCENE_224"},  // STG8_07
    {391, 391, "las_19", 0, "SPEECH_SCENE_225"},  // STG8_08
    {392, 392, "las_22", 0, "SPEECH_SCENE_024"},  // STG8_09
    {393, 393, "las_22", 0, "SPEECH_SCENE_025"},  // STG8_10
    {394, 394, "las_20", 0, "SPEECH_SCENE_226"},  // STG8_11
    {395, 395, "las_24", 0, "SPEECH_SCENE_227"},  // STG8_12
    {396, 396, "las_24", 0, "SPEECH_SCENE_024"},  // STG8_13
    {397, 397, "las_25", 0, "SPEECH_SCENE_025"},  // STG8_14
    {398, 398, "las_28", 0, "SPEECH_SCENE_228"},  // STG8_14_01
    {399, 399, "las_28", 0, "SPEECH_SCENE_229"},  // STG8_15
    {400, 400, "las_29", 0, "SPEECH_SCENE_230"},  // STG8_16
    {401, 401, "gor_01", 0, "SPEECH_SCENE_231"},  // STG8_16
    {401, 401, "usu_00", 0, "SPEECH_SCENE_232"},  // STG8_16
    {401, 401, "las_29", 0, "SPEECH_SCENE_233"},  // STG8_END
    {402, 402, "gor_00", 0, "SPEECH_SCENE_234"},  // STG8_END
    {402, 402, "muj_21", 0, "SPEECH_SCENE_235"},  // STG8_END
    {402, 402, "aaa_00", 0, "SPEECH_SCENE_236"},  // STG9_00
    {402, 402, "gor_02", 0, "SPEECH_SCENE_237"},  // STG8_END
    {402, 402, "hei_00", 0, "SPEECH_SCENE_238"},  // STG8_END
    {402, 402, "nok_01", 0, "SPEECH_SCENE_239"},  // STG8_END
    {402, 402, "tou_08", 0, "SPEECH_SCENE_240"},  // STG8_END
    {402, 402, "usu_00", 0, "SPEECH_SCENE_241"},  // STG8_END
    {402, 402, "muj_20", 0, "SPEECH_SCENE_242"},  // STG8_END
    {402, 402, "gor_01", 0, "SPEECH_SCENE_243"},  // STG8_END
    {402, 402, "pik_04", 0, "SPEECH_SCENE_244"},  // STG8_END
    {402, 402, "tik_00", 0, "SPEECH_SCENE_245"},  // STG8_END
    {403, 403, "end_00", 0, "SPEECH_SCENE_246"},  // STG9_01
    {404, 404, "gor_00", 0, "SPEECH_SCENE_247"},  // STG9_02
};

/** The names in braces in the texts are said as the game has them in its language, else as they stand there. */
const struct {
    const char16_t* name;
    const char* game;  // the label of a text, or an item
} s_Names[] = {
    {u"Hooktail", "btl_un_gonbaba"},
    {u"Gloomtail", "btl_un_bunbaba"},
    {u"Goombella", "btl_un_christine"},
    {u"Koops", "btl_un_nokotarou"},
    {u"Flurrie", "btl_un_clauda"},
    {u"Vivian", "btl_un_vivian"},
    {u"Bobbery", "btl_un_sanders"},
    {u"Yoshi", "btl_un_yoshi"},
    {u"Ms. Mowz", "btl_un_chuchurina"},
    {u"Lord Crump", "btl_un_kanbu1"},
    {u"Beldam", "btl_un_majolyne1"},
    {u"Marilyn", "btl_un_marilyn1"},
    {u"Kammy Koopa", "btl_un_kamec_obaba"},
    {u"Doopliss", "btl_un_rampell"},
    {u"Cortez", "btl_un_cortez"},
    {u"Blooper", "btl_un_gesso"},
    {u"Frankly", "btl_un_frankli"},
    {u"Bowser", "btl_un_koopa"},
    {u"Grodus", "btl_un_batten_leader"},
    {u"Shadow Queen", "btl_un_shadow_queen"},
    {u"Rawk Hawk", "btl_un_champion"},
    {u"Macho Grubba", "btl_un_macho_gance"},
    {u"Magnus von Grapple", "btl_un_magnum_battender"},
    {u"Magnus von Grapple 2.0", "btl_un_magnum_battender_mkii"},
    {u"Smorg", "btl_un_moamoa"},
    {u"Magical Map", "ITEM_KEY_TREASURE_MAP"},
    {u"Sun Stone", "ITEM_KEY_SUN_STONE"},
    {u"Moon Stone", "ITEM_KEY_MOON_STONE"},
    {u"Necklace", "ITEM_KEY_NECKLACE"},
    {u"Super Boots", "ITEM_KEY_BOOTS_LV2"},
    {u"Ultra Boots", "in_boots_3"},
    {u"Super Hammer", "in_hammer_2"},
    {u"Ultra Hammer", "ITEM_KEY_HAMMER_LV3"},
    {u"Galley Pot", "ITEM_KEY_CHUUBOU_NO_NABE"},
    {u"Autograph", "ITEM_KEY_TRAIN_SIGN"},
    {u"Ragged Diary", "ITEM_KEY_GHOST_DIARY"},
    {u"Blanket", "ITEM_KEY_MOUFU"},
    {u"Vital Paper", "ITEM_KEY_DAIJISOUNA_KAMI"},
    {u"Briefcase", "ITEM_KEY_DAIJISOUNA_KABAN"},
    {u"Data Disk", "ITEM_KEY_DATA_DISK"},
    {u"Diamond Star", "ITEM_KEY_DIAMOND_STAR"},
    {u"Emerald Star", "ITEM_KEY_EMERALDSTAR"},
    {u"Gold Star", "ITEM_KEY_GOLD_STAR"},
    {u"Ruby Star", "ITEM_KEY_RUBYSTAR"},
    {u"Sapphire Star", "ITEM_KEY_SAPPHIRESTAR"},
    {u"Garnet Star", "ITEM_KEY_GARNETSTAR"},
    {u"Crystal Star", "ITEM_KEY_CRYSTAL_STAR"},
    {u"Rogueport", "menu_monosiri_gor"},
    {u"Rogueport Sewers", "menu_monosiri_tik"},
    {u"Petal Meadows", "menu_monosiri_hei"},
    {u"Petalburg", "menu_monosiri_nok"},
    {u"Hooktail Castle", "menu_monosiri_gon"},
    {u"Boggly Woods", "menu_monosiri_win"},
    {u"Great Tree", "menu_monosiri_mri"},
    {u"Glitzville", "menu_monosiri_tou"},
    {u"Twilight Town", "menu_monosiri_usu"},
    {u"Creepy Steeple", "menu_monosiri_jin"},
    {u"Keelhaul Key", "menu_monosiri_muj"},
    {u"Pirate's Grotto", "menu_monosiri_dou"},
    {u"Excess Express", "menu_monosiri_rsh"},
    {u"Riverside Station", "menu_monosiri_eki"},
    {u"Poshley Heights", "menu_monosiri_pik"},
    {u"Fahr Outpost", "menu_monosiri_bom"},
    {u"X-Naut Fortress", "menu_monosiri_aji"},
    {u"Palace of Shadow", "menu_monosiri_las"},
    {u"Twilight Trail", "menu_monosiri_gra"},
    {u"Pit of 100 Trials", "glossary_map_jon"},
    {u"Bonetail", "btl_un_zonbaba"},
};

std::u16string GetGameName(const std::u16string& name) {
    for (const auto& entry : s_Names) {
        if (name != entry.name) {
            continue;
        }
        const char* label = entry.game;
        if (strncmp(label, "ITEM_", 5) == 0) {
            const wld::fld::item::ItemData* item = wld::fld::data::GetItemData(label);
            label = item != nullptr ? item->labelName : nullptr;
        }
        const std::u16string text = label != nullptr ? pce::hud::GetGameText(label) : u"";
        return text.empty() ? name : text;
    }
    return name;
}

std::u16string FillNames(std::u16string text) {
    for (size_t at = 0; (at = text.find(u'{', at)) != std::u16string::npos;) {
        const size_t end = text.find(u'}', at);
        if (end == std::u16string::npos) {
            break;
        }
        const std::u16string name = GetGameName(text.substr(at + 1, end - at - 1));
        text.replace(at, end + 1 - at, name);
        at += name.size();
    }
    return text;
}

const s32 WAIT_MAX = 300;   // frames; a scene that talks for so long without a pause is past what would be said
const s32 STEPS_MAX = 4;    // the story moves on by no more than these at once; more is another file

bool s_IsSaid[std::size(s_Scenes)];
s32 s_LastStory = -1;
s32 s_From;  // the first step that this room has gone through and not everything was said of
std::string s_LastMap;
const Scene* s_Next;
const char* s_NextOther;  // the label of what is said besides the scenes
s32 s_Waited;

enum class Film { NOT_YET, PLAYS, OVER };
Film s_Film = Film::NOT_YET;

/** The film before the title comes again and again while nobody presses anything, and is told each time. */
void FollowFilm() {
    if (pouch::g_PouchData->mapName != "dmo_00") {
        s_Film = Film::NOT_YET;
    } else if (mov::g_Manager != nullptr && !mov::g_Manager->m_Movies.empty()) {
        if (s_Film != Film::PLAYS) {
            s_IsSaid[0] = s_IsSaid[1] = false;
        }
        s_Film = Film::PLAYS;
    } else if (s_Film == Film::PLAYS) {
        s_Film = Film::OVER;
    }
}

bool PlaysNow(const Scene& scene, s32 story) {
    if (&scene == &s_Scenes[0] || &scene == &s_Scenes[1]) {
        // The legend is a film, and the square is seen after it.
        if (s_Film != (&scene == &s_Scenes[0] ? Film::PLAYS : Film::OVER)) {
            return false;
        }
    }
    return scene.last >= s_From && scene.first <= story && pouch::g_PouchData->mapName == scene.map;
}

const Scene* FindUnsaid(s32 story) {
    for (size_t i = 0; i < std::size(s_Scenes); i++) {
        if (!s_IsSaid[i] && PlaysNow(s_Scenes[i], story)) {
            return &s_Scenes[i];
        }
    }
    return nullptr;
}

/** A step is often passed within a frame, so every step since the room was entered counts. */
void FollowStory(s32 story) {
    if (story < s_LastStory) {
        std::fill(std::begin(s_IsSaid), std::end(s_IsSaid), false);  // another file
        s_Next = nullptr;
        s_From = story;
    } else if (pouch::g_PouchData->mapName != s_LastMap.c_str()) {
        s_From = s_LastStory >= 0 && story - s_LastStory <= STEPS_MAX ? s_LastStory : story;
    } else if (story > s_LastStory) {
        s_From = std::min(s_From, s_LastStory);
    } else if (s_Next == nullptr && s_From < story && FindUnsaid(story) == nullptr) {
        s_From = story;
    }
    s_LastStory = story;
    s_LastMap = pouch::g_PouchData->mapName.c_str();
}

/** The Troubles that Mario holds, a bit for each number. */
u32 GetTroubles() {
    int held[32] = {};
    const int count = std::min(portTroublesHeld(held), static_cast<int>(std::size(held)));
    u32 troubles = 0;
    for (int i = 0; i < count; i++) {
        troubles |= held[i] > 0 && held[i] < 32 ? 1u << held[i] : 0;
    }
    return troubles;
}

s32 s_Trouble;  // the one that s_NextOther tells of

/** The last floor of the Pit of 100 Trials, and a Trouble taken on or solved. */
void LookForOthers(bool isAnotherFile) {
    static bool s_WasLastFloor = false;
    static u32 s_Troubles = 0;
    static bool s_IsKnown = false;
    const bool isLastFloor = pouch::g_PouchData->mapName.compare(0, 4, "jon_") == 0 && pouch::g_Switch->getGsw("GSW_JON_FLOOR") == 99;
    const u32 troubles = GetTroubles(), changed = troubles ^ s_Troubles;
    if (isLastFloor && !s_WasLastFloor) {
        s_NextOther = "SPEECH_SCENE_PIT";
        s_Waited = 0;
    } else if (s_IsKnown && !isAnotherFile && changed != 0 && (changed & (changed - 1)) == 0) {  // (several at once are another file's)
        const s32 number = __builtin_ctz(changed);
        if ((troubles & changed) != 0) {
            s_NextOther = "SPEECH_SCENE_TROUBLE";
        } else if (portNotesTroubleSolved(number) == 1) {
            s_NextOther = "SPEECH_SCENE_TROUBLE_SOLVED";
        }
        s_Trouble = number;
        s_Waited = 0;
    }
    s_WasLastFloor = isLastFloor;
    s_Troubles = troubles;
    s_IsKnown = true;
}

/** Puts the Trouble's title and client in the sentence. False: the board's texts aren't loaded yet. */
bool FillTrouble(std::u16string* text) {
    char client[96], title[256];
    portNotesTroubleText(s_Trouble, client, sizeof(client), title, sizeof(title));
    if (title[0] == '\0') {
        return false;
    }
    const struct {
        const char16_t* place;
        const char* words;
    } parts[] = {{u"{Trouble}", title}, {u"{Client}", client}};
    for (const auto& part : parts) {
        const size_t at = text->find(part.place);
        if (at != std::u16string::npos) {
            std::u16string words = pce::features::ToWide(part.words);
            std::replace(words.begin(), words.end(), u'\n', u' ');  // (the board's lines)
            text->replace(at, std::u16string(part.place).size(), words);
        }
    }
    return true;
}

const pce::paper_cut::Setting s_IsOn("scene_describe");

/** The words are Paper Cut's, which has them in every language of its menus. */
std::u16string Translate(const char* label) {
    return pce::features::ToWide(portTrGame(pce::shared::ToUtf8(pce::hud::GetText(label)).c_str()));
}

pce::features::EachFrame s_Frame([] {
    if (!pce::hud::IsInGame() || pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return;
    }
    const s32 story = story_events::GetHere();
    const bool isAnotherFile = story < s_LastStory;
    FollowFilm();
    FollowStory(story);
    LookForOthers(isAnotherFile);
    if (!s_IsOn.IsOn() || !speech::IsReading() || wld::fld::g_Manager->isBattle() || pce::features::IsModeOn()) {
        s_Next = nullptr;
        s_NextOther = nullptr;
        s_From = story;
        return;
    }
    if (s_Next != nullptr && !PlaysNow(*s_Next, story)) {
        s_Next = nullptr;  // over before it could be said
    }
    if (s_Next == nullptr) {
        s_Next = FindUnsaid(story);
        if (s_Next != nullptr) {
            s_IsSaid[s_Next - s_Scenes] = true;
            s_Waited = 0;
        }
    }
    if (s_Next == nullptr && s_NextOther == nullptr) {
        return;
    }
    if (message_pages::IsAnyOpen() || speech::IsSpeaking()) {
        if (++s_Waited > WAIT_MAX) {
            s_Next = nullptr;
            s_NextOther = nullptr;
        }
        return;
    }
    std::u16string text;
    if (s_Next != nullptr) {
        if (s_Next->chapter != 0) {
            text = Translate(("SPEECH_CHAPTER_" + std::to_string(s_Next->chapter)).c_str()) + u". ";
        }
        text += Translate(s_Next->label);
        s_Next = nullptr;
    } else {
        text = Translate(s_NextOther);
        if (strncmp(s_NextOther, "SPEECH_SCENE_TROUBLE", 20) == 0 && !FillTrouble(&text)) {
            s_NextOther = ++s_Waited > WAIT_MAX ? nullptr : s_NextOther;
            return;
        }
        s_NextOther = nullptr;
    }
    speech::Describe(FillNames(text));
});

}  // namespace
