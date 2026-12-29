// The font files of each language.
// Values are the original executable's; objects without an initialiser start at zero there too.

#include "font/manager.h"

namespace font {

namespace {

const FontFileEntry s_FontFilesChinese[FONT_FILE_COUNT] = {
    {"cn/DFYuanW7-A.bffnt", 0}, {"cn/YoshiFont_CN.bfttf", 0}, {"MARIO-Solid.bffnt", 0}, {nullptr, 0},
    {"MARIO-Outline.bffnt", 0}, {"MARIO-OutlineL.bffnt", 0}, {nullptr, 0}, {"nintendo_ext_003.bffnt", 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {"cn/DFP_GBHBC-Solid.bffnt", 0}, {nullptr, 0}, {"cn/DFP_GBHBC-Outline.bffnt", 0},
    {"cn/DFP_GBHBC-OutlineL.bffnt", 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 37}, {nullptr, 0}, {"cn/DFYuanW7-A.bffnt", 0}, {"cn/DFYuanW7-A.bffnt", 0},
    {"cn/DFYuanW7-A.bffnt", 0}, {"cn/DFYuanW7-A.bffnt", 0}, {"cn/DFYuanW7-A.bffnt", 0}, {"cn/DFYuanW7-A.bffnt", 0},
};

const FontFileEntry s_FontFilesKorean[FONT_FILE_COUNT] = {
    {"kr/AsiaKDREAM6-R.bffnt", 0}, {"kr/YoshiFont_KR.bfttf", 0}, {"MARIO-Solid.bffnt", 0}, {nullptr, 0},
    {"MARIO-Outline.bffnt", 0}, {"MARIO-OutlineL.bffnt", 0}, {nullptr, 0}, {"nintendo_ext_003.bffnt", 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {"kr/AsiaKPONM-R-Solid.bffnt", 0}, {nullptr, 0},
    {"kr/AsiaKPONM-R-Outline.bffnt", 0}, {"kr/AsiaKPONM-R-OutlineL.bffnt", 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {"kr/AsiaKDNR-H.EXT.bffnt", 0},
};

const FontFileEntry s_FontFilesTaiwan[FONT_FILE_COUNT] = {
    {"tw/DFPNYuanXBold-B5.bffnt", 0}, {"tw/YoshiFont_TW.bfttf", 0}, {"MARIO-Solid.bffnt", 0}, {nullptr, 0},
    {"MARIO-Outline.bffnt", 0}, {"MARIO-OutlineL.bffnt", 0}, {nullptr, 0}, {"nintendo_ext_003.bffnt", 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {"tw/DFPT_HBC-Solid.bffnt", 0}, {nullptr, 0}, {"tw/DFPT_HBC-Outline.bffnt", 0},
    {"tw/DFPT_HBC-OutlineL.bffnt", 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {"tw/DFPT_R9.EXT.bffnt", 0},
};

const FontFileEntry s_FontFilesJapanese[FONT_FILE_COUNT] = {
    {"FOT-SuraCapiePro_B.bffnt", 0}, {"YoshiFont_JP.bfotf", 0}, {"MARIO-Solid.bffnt", 0}, {nullptr, 0},
    {"MARIO-Outline.bffnt", 0}, {"MARIO-OutlineL.bffnt", 0}, {nullptr, 0}, {"nintendo_ext_003.bffnt", 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0},
};

const FontFileEntry s_FontFilesLatin[FONT_FILE_COUNT] = {
    {"FOT-PopJoy_Std.bffnt", 0}, {"YoshiFont_EN.bfotf", 0}, {"MARIO-Solid.bffnt", 0}, {nullptr, 0},
    {"MARIO-Outline.bffnt", 0}, {"MARIO-OutlineL.bffnt", 0}, {nullptr, 0}, {"nintendo_ext_003.bffnt", 0},
    {nullptr, 0}, {nullptr, 54}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0},
    {nullptr, 0}, {nullptr, 0},
};

}  // namespace

extern const LanguageFonts g_LanguageFonts[LANGUAGE_FONTS_COUNT] = {
    {0, s_FontFilesJapanese}, {1, s_FontFilesLatin}, {2, s_FontFilesLatin}, {3, s_FontFilesLatin},
    {4, s_FontFilesLatin}, {5, s_FontFilesLatin}, {6, s_FontFilesChinese}, {7, s_FontFilesKorean},
    {8, s_FontFilesLatin}, {9, s_FontFilesLatin}, {10, s_FontFilesLatin}, {11, s_FontFilesTaiwan},
    {12, s_FontFilesLatin}, {13, s_FontFilesLatin}, {14, s_FontFilesLatin}, {15, s_FontFilesChinese},
    {16, s_FontFilesTaiwan},
};

}  // namespace font
