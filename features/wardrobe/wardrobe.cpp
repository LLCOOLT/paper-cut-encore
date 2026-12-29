// Colours of the player's choosing for parts of the characters, for the line round them, for the banners of the status bar and
// for the pages of the menu. A part is a range of colours in some of the pictures: such pixels move to the new colour with
// their shading kept. Only pictures change, so nothing that the game does depends on it.
//
// The colours, their choices, the themes and what may be worn are Paper Cut's (settings/features/cosmetics_rules.h). Here is
// where each part lies on this game's pictures.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "../framework/kit.h"
#include "../play_as/faces.h"
#include "bc3.h"
#include "bc7.h"
#include "features/cosmetics_rules.h"
#include "outline.h"
#include "png.h"
#include "port/brothers.h"
#include "port/gold_look.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "skins.h"
#include "wardrobe.h"

namespace pce {
namespace wardrobe {
namespace {

Hsl ToHsl(const float* rgb) {
    const float high = std::max({rgb[0], rgb[1], rgb[2]}), low = std::min({rgb[0], rgb[1], rgb[2]}), range = high - low;
    Hsl hsl = {0.0f, 0.0f, (high + low) / 2.0f};
    if (range > 1e-5f) {
        hsl.saturation = range / (hsl.lightness > 0.5f ? 2.0f - high - low : high + low);
        hsl.hue = high == rgb[0]   ? (rgb[1] - rgb[2]) / range + (rgb[1] < rgb[2] ? 6.0f : 0.0f)
                  : high == rgb[1] ? (rgb[2] - rgb[0]) / range + 2.0f
                                   : (rgb[0] - rgb[1]) / range + 4.0f;
        hsl.hue *= 60.0f;
    }
    return hsl;
}

void ToRgb(const Hsl& hsl, float* rgb) {
    const float reach = hsl.saturation * std::min(hsl.lightness, 1.0f - hsl.lightness);
    const float start[3] = {0.0f, 8.0f, 4.0f};
    for (int i = 0; i < 3; i++) {
        float at = start[i] + hsl.hue / 30.0f;
        at -= floorf(at / 12.0f) * 12.0f;
        rgb[i] = hsl.lightness - reach * std::max(-1.0f, std::min({at - 3.0f, 9.0f - at, 1.0f}));
    }
}

/** How far `x` is on the way from `from` to `to`, 0 to 1. */
float Ramp(float x, float from, float to) { return std::min(std::max((x - from) / (to - from), 0.0f), 1.0f); }
/** The way round the hues, -180 to 180. */
float GetTurn(float from, float to) {
    const float turn = to - from;
    return turn > 180.0f ? turn - 360.0f : turn < -180.0f ? turn + 360.0f : turn;
}

/** Paper Cut's slot of each part, and the part's usual colour in this game's pictures. */
const struct {
    int slot;
    Hsl usual;
} PARTS[PART_COUNT] = {
    {PORT_COSMETIC_CAP, {10.0f, 0.84f, 0.52f}},
    {PORT_COSMETIC_OVERALLS, {234.0f, 0.84f, 0.57f}},
    {PORT_COSMETIC_PARTNER, {45.0f, 0.89f, 0.48f}},
    {PORT_COSMETIC_GOOMBELLA_HELMET, {68.0f, 0.32f, 0.72f}},
    {PORT_COSMETIC_KOOPS_SHELL, {127.0f, 0.72f, 0.34f}},
    {PORT_COSMETIC_KOOPS_HOODIE, {212.0f, 0.32f, 0.7f}},
    {PORT_COSMETIC_FLURRIE_HAIR, {250.0f, 0.52f, 0.66f}},
    {PORT_COSMETIC_FLURRIE_DRESS, {245.0f, 0.32f, 0.8f}},
    {PORT_COSMETIC_BOBBERY_BODY, {31.0f, 0.35f, 0.24f}},
    {PORT_COSMETIC_BOBBERY_FUSE, {44.0f, 0.65f, 0.48f}},
    {PORT_COSMETIC_VIVIAN, {291.0f, 0.48f, 0.32f}},
    {PORT_COSMETIC_VIVIAN_HAT, {345.0f, 0.68f, 0.48f}},
    {PORT_COSMETIC_VIVIAN_HAIR, {3.0f, 0.65f, 0.76f}},
    {PORT_COSMETIC_MOWZ_MASK, {9.0f, 0.82f, 0.44f}},
    {PORT_COSMETIC_MOWZ_CAPE, {9.0f, 0.82f, 0.5f}},
    // One slot for all of her jewelry, but the earring moves from its own green.
    {PORT_COSMETIC_FLURRIE_JEWELRY, {50.0f, 0.75f, 0.55f}},
    {PORT_COSMETIC_FLURRIE_JEWELRY, {158.0f, 0.5f, 0.38f}},
    {PORT_COSMETIC_HUD_HP, {357.0f, 1.0f, 0.75f}},
    {PORT_COSMETIC_HUD_FP, {34.0f, 1.0f, 0.65f}},
    {PORT_COSMETIC_HUD_SP, {203.0f, 0.78f, 0.66f}},
    // The pages have many colours, and all become shades of one: see Tint.
    {PORT_COSMETIC_HUD_MENU, {0.0f, 0.6f, 0.5f}},
    {PORT_COSMETIC_LUIGI_CAP, {120.0f, 0.44f, 0.44f}},
    {PORT_COSMETIC_LUIGI_OVERALLS, {233.0f, 0.9f, 0.57f}},
    {PORT_COSMETIC_PEACH_DRESS, {328.0f, 0.85f, 0.79f}},
    {PORT_COSMETIC_PEACH_CROWN, {50.0f, 0.88f, 0.57f}},
    {PORT_COSMETIC_PEACH_HAIR, {48.0f, 0.93f, 0.6f}},
    {PORT_COSMETIC_PEACH_GLOVES, {210.0f, 0.05f, 0.86f}},
    {PORT_COSMETIC_PEACH_EARRINGS, {204.0f, 0.68f, 0.44f}},
    {PORT_COSMETIC_PEACH_SHOES, {325.0f, 0.72f, 0.74f}},
    {PORT_COSMETIC_BOWSER_SHELL, {134.0f, 0.55f, 0.36f}},
    {PORT_COSMETIC_BOWSER_HAIR, {12.0f, 0.7f, 0.54f}},
    {PORT_COSMETIC_BOWSER_SKIN, {31.0f, 0.76f, 0.48f}},
    {PORT_COSMETIC_BOWSER_SPIKES, {49.0f, 0.83f, 0.63f}},
    {PORT_COSMETIC_BOWSER_BRACELETS, {0.0f, 0.02f, 0.48f}},
};

/** The pixels of a part: those within `reach` degrees of a hue, less and less of them up to `soft` further. */
struct Range {
    PartId part;
    float hue, reach, soft, saturation, darkest, lightest;
    const char* textures;  // only in textures whose names begin with one of these words; null: in all
    // Only in this piece of the picture, from 0 to 1 across and down; a right side of 0: in all of it.
    float left, top, right, bottom;
    // A white or grey part: it has no hue, and its pixels are no MORE saturated than `saturation`.
    bool isGrey;
};
// Not Mario's skin (more orange and lighter) nor his hair and moustache (browner). The second is the cap's highlight.
const Range MARIO[] = {
    {PART_CAP, 4.0f, 12.0f, 4.0f, 0.5f, 0.2f, 0.6f, nullptr},
    {PART_CAP, 17.0f, 7.0f, 3.0f, 0.78f, 0.47f, 0.62f, nullptr},
    {PART_OVERALLS, 230.0f, 25.0f, 10.0f, 0.25f, 0.08f, 0.8f, nullptr},
};
// On his face the red has to be stronger, or it is his tongue.
const Range MARIO_FACE[] = {
    {PART_CAP, 4.0f, 12.0f, 4.0f, 0.75f, 0.2f, 0.6f, nullptr},
    {PART_CAP, 17.0f, 7.0f, 3.0f, 0.78f, 0.47f, 0.62f, nullptr},
};
const Range GOOMBELLA[] = {
    // Her hair by itself, and the pictures of her in one piece.
    {PART_HAIR, 45.0f, 10.0f, 6.0f, 0.55f, 0.3f, 0.8f, "Hair Pose"},
    // Not the lamp ("Hat_C").
    {PART_HELMET, 70.0f, 12.0f, 5.0f, 0.1f, 0.36f, 0.95f, "Hat_A Hat_B Hat_Back_A"},
    {PART_HELMET, 70.0f, 12.0f, 5.0f, 0.2f, 0.36f, 0.95f, "Pose"},
};
const Range KOOPS[] = {
    {PART_KOOPS_SHELL, 124.0f, 18.0f, 8.0f, 0.4f, 0.14f, 0.8f, "Body TurtleShell Pose"},
    // The shine at the top of the shell is a yellower green.
    {PART_KOOPS_SHELL, 100.0f, 24.0f, 8.0f, 0.3f, 0.16f, 0.6f, "Body"},
    // The sleeves are in the pictures of the arms. Not his trousers, a deeper blue.
    {PART_KOOPS_HOODIE, 210.0f, 10.0f, 6.0f, 0.18f, 0.4f, 0.9f, "Body Hood Hand Pose"},
};
const Range FLURRIE[] = {
    // Not her face beside it, which is paler. At the back the hair has pictures of its own.
    {PART_FLURRIE_HAIR, 252.0f, 9.0f, 4.0f, 0.44f, 0.36f, 0.8f, "Face.0 FaceThickness"},
    {PART_FLURRIE_HAIR, 252.0f, 12.0f, 4.0f, 0.3f, 0.34f, 0.9f, "Hair"},
    // The arms are sleeves up to the bracelets; the hands and the face stay.
    {PART_FLURRIE_DRESS, 243.0f, 18.0f, 6.0f, 0.12f, 0.45f, 0.95f, "Body Chest Arm ForeArm UpperArm"},
    // The beads and the bracelets, and the earring.
    {PART_FLURRIE_GOLD, 46.0f, 14.0f, 5.0f, 0.3f, 0.16f, 0.95f, "Accessory_A Hand"},
    {PART_FLURRIE_EARRING, 156.0f, 22.0f, 8.0f, 0.2f, 0.12f, 0.95f, "Accessory_Back Face.0 FaceThickness"},
};
const Range BOBBERY[] = {
    // Not the red he turns before he goes off.
    {PART_BOBBERY_BODY, 31.0f, 8.0f, 3.0f, 0.25f, 0.18f, 0.6f, "Body Bomb"},
    {PART_BOBBERY_FUSE, 43.0f, 9.0f, 4.0f, 0.3f, 0.2f, 0.9f, "Fuse"},
};
const Range VIVIAN[] = {
    {PART_VIVIAN_BODY, 288.0f, 18.0f, 6.0f, 0.2f, 0.17f, 0.6f, "Arm Body Face Pose AnmPose"},
    {PART_VIVIAN_HAT, 340.0f, 14.0f, 5.0f, 0.5f, 0.2f, 0.7f, "Hat Pose"},
    {PART_VIVIAN_HAT, 352.0f, 10.0f, 5.0f, 0.5f, 0.2f, 0.5f, "AnmPose"},
    {PART_VIVIAN_HAIR, 2.0f, 13.0f, 5.0f, 0.28f, 0.4f, 0.95f, "Hair"},
    {PART_VIVIAN_HAIR, 2.0f, 11.0f, 4.0f, 0.3f, 0.6f, 0.95f, "Pose"},
    {PART_VIVIAN_HAIR, 12.0f, 14.0f, 5.0f, 0.4f, 0.7f, 0.95f, "AnmPose"},
};
// Not her ear, a paler pink. She has no cape in this game; her shoes, which have its colour in the GameCube version, take it.
// Her disguise in town has no mask.
const Range MOWZ[] = {
    {PART_MOWZ_MASK, 6.0f, 10.0f, 4.0f, 0.68f, 0.2f, 0.62f, "Body"},
    {PART_MOWZ_CAPE, 9.0f, 12.0f, 5.0f, 0.6f, 0.24f, 0.66f, "Foot"},
};
// Not the white edge of the banners. The two colours a block is made of are often a yellower and a redder orange, so that
// the reach has to be wide; the face of the flower beside the FP is kept by its place.
const Range STATUS_UNIT[] = {
    {PART_HP, 356.0f, 14.0f, 8.0f, 0.2f, 0.2f, 0.88f, "Status_Base_Hp Status_Glow_HP"},
    {PART_FP, 36.0f, 16.0f, 6.0f, 0.2f, 0.2f, 0.88f, "Status_Base_Fp Status_Glow_FP"},
};
const Range STATUS[] = {{PART_STAR_POWER, 200.0f, 22.0f, 8.0f, 0.2f, 0.2f, 0.88f, "Status_Base_SpSkill Status_Glow_SpSkil"}};
// The sheets of paper the pages are made of, what lies behind their lists, and the tabs.
const Range MENU[] = {
    {PART_MENU, 0.0f, 180.0f, 1.0f, 0.06f, 0.0f, 1.0f,
     "Sheet_ Tab. Wdw_MAR Wdw_SpSkill MAR_Controller_Wdw Badge_BaseKey Item_BaseKey Item_SelectCategory Item_lock Log_List_BaseKey "
     "Log_Memo_BaseKey Log_Memo_SelectCategory Log_Memo_SubTitle Log_Memo_lock Log_ArtGallery_BaseKey Log_Gallery_BaseKey "
     "Log_StarStone_BaseKey Log_Map_BaseKey BG_Artview List_Enemy_Info PartyChange_Access Party_BG Party_Select"},
};
// The page with the open book: only its blue paper.
const Range MENU_BOOK[] = {{PART_MENU, 215.0f, 30.0f, 8.0f, 0.12f, 0.0f, 1.0f, "Sheet_ List_Enemy_Info"}};

const Range LUIGI[] = {
    {PART_LUIGI_CAP, 114.0f, 20.0f, 8.0f, 0.25f, 0.2f, 0.75f, "Arm Body Cap.0"},
    {PART_LUIGI_OVERALLS, 233.0f, 18.0f, 8.0f, 0.4f, 0.2f, 0.85f, "Body"},
};
const Range PEACH[] = {
    // Not the blue stone at her neck nor its gold.
    {PART_PEACH_DRESS, 330.0f, 20.0f, 8.0f, 0.3f, 0.32f, 0.95f, "Body Shoulder Skirt Lace"},
    {PART_PEACH_SHOES, 326.0f, 20.0f, 8.0f, 0.35f, 0.4f, 0.95f, "Foot"},
    {PART_PEACH_GLOVES, 0.0f, 180.0f, 1.0f, 0.2f, 0.5f, 1.0f, "Hand", 0.0f, 0.0f, 0.0f, 0.0f, true},
    {PART_PEACH_EARRINGS, 204.0f, 25.0f, 8.0f, 0.35f, 0.2f, 0.9f, "Earring"},
    // The crown and the hair have the same gold, and are one picture from the front. The first range that fits counts.
    {PART_PEACH_CROWN, 48.0f, 13.0f, 6.0f, 0.5f, 0.32f, 0.85f, "Crown Hair_A.003"},
    {PART_PEACH_CROWN, 48.0f, 13.0f, 6.0f, 0.5f, 0.32f, 0.85f, "Hair_A", 0.3f, 0.0f, 0.75f, 0.338f},
    {PART_PEACH_CROWN, 48.0f, 13.0f, 6.0f, 0.5f, 0.32f, 0.85f, "Hair_A.006", 0.3f, 0.0f, 0.75f, 0.375f},
    {PART_PEACH_CROWN, 48.0f, 13.0f, 6.0f, 0.5f, 0.32f, 0.85f, "Hair_Back_E", 0.3f, 0.0f, 0.7f, 0.178f},
    {PART_PEACH_HAIR, 48.0f, 13.0f, 6.0f, 0.5f, 0.32f, 0.85f, "Hair Ponytail"},
};
const Range BOWSER[] = {
    {PART_BOWSER_SHELL, 138.0f, 20.0f, 8.0f, 0.35f, 0.18f, 0.75f, "Eyebrow Eyelids Face_Back Head Shell Body_front"},
    {PART_BOWSER_HAIR, 12.0f, 13.0f, 5.0f, 0.45f, 0.36f, 0.68f, "Eyebrow Hair"},
    // In the picture of him from the front the mouth is as red as the hair above it.
    {PART_BOWSER_HAIR, 12.0f, 10.0f, 4.0f, 0.5f, 0.36f, 0.68f, "Body_front", 0.0f, 0.0f, 1.0f, 0.3f},
    // Not the paler belly and soles.
    {PART_BOWSER_SKIN, 28.0f, 9.0f, 3.0f, 0.62f, 0.3f, 0.6f, "Arm Body Foot Hand"},
    {PART_BOWSER_SPIKES, 48.0f, 8.0f, 5.0f, 0.4f, 0.38f, 0.85f, "Face_Back.001 Face_Back.002 Head Shell Body_Back_B"},
    // Not the belly, whose shades are near: the spikes on his tail.
    {PART_BOWSER_SPIKES, 49.0f, 8.0f, 4.0f, 0.5f, 0.38f, 0.85f, "Body.0 Body_Back_A", 0.6f, 0.0f, 1.0f, 1.0f},
    {PART_BOWSER_SPIKES, 49.0f, 8.0f, 4.0f, 0.5f, 0.38f, 0.85f, "Body_front", 0.0f, 0.0f, 1.0f, 0.36f},
    // Not the claws, which are lighter.
    {PART_BOWSER_BRACELETS, 0.0f, 180.0f, 1.0f, 0.14f, 0.27f, 0.62f, "Arm HandL Hand_A", 0.0f, 0.0f, 0.0f, 0.0f, true},
    // The right hand lies in the shadow, its claws as well.
    {PART_BOWSER_BRACELETS, 0.0f, 180.0f, 1.0f, 0.14f, 0.27f, 0.46f, "HandR", 0.0f, 0.0f, 0.0f, 0.0f, true},
    {PART_BOWSER_BRACELETS, 0.0f, 180.0f, 1.0f, 0.1f, 0.27f, 0.6f, "Body_front", 0.0f, 0.42f, 1.0f, 0.62f, true},
    {PART_BOWSER_BRACELETS, 0.0f, 180.0f, 1.0f, 0.14f, 0.27f, 0.62f, "Body.0", 0.0f, 0.0f, 0.4f, 0.5f, true},
};

/** The line round a character. */
struct Outline {
    const char* who;  // the character's name in skins and their files
    int slot;        // Paper Cut's
    s32 brightest;         // no line of the character is brighter
    const char* others;    // not in textures whose names begin with one of these words: drawings of their own, or things held
};
const Outline OUTLINE_MARIO = {"mario", PORT_COSMETIC_MARIO_OUTLINE, 100, ""};
const Outline OUTLINE_GOOMBELLA = {"goombella", PORT_COSMETIC_GOOMBELLA_OUTLINE, 116, "Eye Mouth Tear Title Shadow Book"};
const Outline OUTLINE_KOOPS = {"koops", PORT_COSMETIC_KOOPS_OUTLINE, 104, "Eye Mouth Tear Title Shadow Crack"};
const Outline OUTLINE_FLURRIE = {"flurrie", PORT_COSMETIC_FLURRIE_OUTLINE, 116, "Eye Mouth Tear Title Shadow"};
const Outline OUTLINE_VIVIAN = {"vivian", PORT_COSMETIC_VIVIAN_OUTLINE, 88, "Eye Mouth Tear Title Shadow"};
const Outline OUTLINE_BOBBERY = {"bobbery", PORT_COSMETIC_BOBBERY_OUTLINE, 76, "Eye Mouth Tear Title Shadow Capshadow Spark"};
const Outline OUTLINE_MOWZ = {"mowz", PORT_COSMETIC_MOWZ_OUTLINE, 96, "Eye Mouth Tear Title Shadow Effect"};
const Outline OUTLINE_YOSHI = {"yoshi", PORT_COSMETIC_YOSHI_OUTLINE, 80, "Eye Tear Title Shadow"};

const Outline OUTLINE_LUIGI = {"luigi", PORT_COSMETIC_LUIGI_OUTLINE, 72, "Eye Title CapShadow HandR.003 HandR.004"};
const Outline OUTLINE_PEACH = {"peach", PORT_COSMETIC_PEACH_OUTLINE, 112, "Eye Mouth Title Lace"};
const Outline OUTLINE_BOWSER = {"bowser", PORT_COSMETIC_BOWSER_OUTLINE, 100, "Eye_ Eyelids Title"};

}  // namespace

/** The texture files of the partners, of the status bar and of the menu. Mario's have rules of their own. */
struct Look {
    const char* files;  // the names of the files
    const Range* ranges;
    size_t count;
    const Outline* outline;
    // Somebody whom the player can play as: whose files these are (PORT_PLAY_AS_*). They change while that one is picked;
    // otherwise it is the one in the story.
    s32 pick;
};

namespace {

const Look LOOK_MARIO = {"", nullptr, 0, &OUTLINE_MARIO};
// Luigi has no pictures from behind: while he is played he has Mario's (play_as_anims/hooks.cpp), in his own colours.
const Look LOOK_MARIO_BACK = {"", nullptr, 0, &OUTLINE_MARIO};
bool IsMario(const Look& look) { return &look == &LOOK_MARIO || &look == &LOOK_MARIO_BACK; }
const Look LOOKS[] = {
    {"KURS KURS_Back", GOOMBELLA, sizeof(GOOMBELLA) / sizeof(Range), &OUTLINE_GOOMBELLA},
    {"NOKT NOKT_Back", KOOPS, sizeof(KOOPS) / sizeof(Range), &OUTLINE_KOOPS},
    {"CLDA CLDA_Back CLDA_High", FLURRIE, sizeof(FLURRIE) / sizeof(Range), &OUTLINE_FLURRIE},
    {"BOMB BOMB_Back", BOBBERY, sizeof(BOBBERY) / sizeof(Range), &OUTLINE_BOBBERY},
    {"VVA VVA_Back VVA_Dot VVA_E", VIVIAN, sizeof(VIVIAN) / sizeof(Range), &OUTLINE_VIVIAN},
    {"TYUR TYUR_Back", MOWZ, sizeof(MOWZ) / sizeof(Range), &OUTLINE_MOWZ},
    {"Unit_Status", STATUS_UNIT, sizeof(STATUS_UNIT) / sizeof(Range), nullptr},
    {"Info_Status", STATUS, sizeof(STATUS) / sizeof(Range), nullptr},
    {"YOSB YOSB_Back YOSBB YOSBB_Back YOSBBL YOSBBL_Back YOSBO YOSBO_Back YOSBP YOSBP_Back YOSBR YOSBR_Back YOSBW YOSBW_Back",
     nullptr, 0, &OUTLINE_YOSHI},
    {"MainMenu_Badge MainMenu_Item MainMenu_Log MainMenu_Log_Gallery MainMenu_Log_List MainMenu_Log_Map MainMenu_Log_Memo "
     "MainMenu_Log_StarStone MainMenu_MAR MainMenu_MAR_Controller MainMenu_Party MainMenu_Setting Tab",
     MENU, sizeof(MENU) / sizeof(Range), nullptr},
    {"MainMenu_Log_List_Enemy", MENU_BOOK, sizeof(MENU_BOOK) / sizeof(Range), nullptr},
    {"LUG", LUIGI, sizeof(LUIGI) / sizeof(Range), &OUTLINE_LUIGI, PORT_PLAY_AS_LUIGI},
    {"PCH PCH_Back PCH_High PCH_High_Back", PEACH, sizeof(PEACH) / sizeof(Range), &OUTLINE_PEACH, PORT_PLAY_AS_PEACH},
    {"KPA KPA_Back KPA_Brothers", BOWSER, sizeof(BOWSER) / sizeof(Range), &OUTLINE_BOWSER, PORT_PLAY_AS_BOWSER},
    // Only faces change in these (play_as/faces.h).
    {"icon AC_SpSkill1_6_TargetIcon AC_SpSkill1_6_HealIcon", nullptr, 0, nullptr},
    {"SaveSlot", nullptr, 0, nullptr},
    {"Mobj_StgLvUpPlateC_btl", nullptr, 0, nullptr},
};

/** Whether the name is one of the words, or begins with one. */
bool IsInWords(const char* words, const char* name, bool isStartEnough) {
    while (*words != '\0') {
        const size_t length = strcspn(words, " ");
        if (strncmp(words, name, length) == 0 && (isStartEnough || name[length] == '\0')) {
            return true;
        }
        words += length + strspn(words + length, " ");
    }
    return false;
}

Hsl Unpack(u32 colour) {
    const float rgb[3] = {(colour >> 16 & 0xff) / 255.0f, (colour >> 8 & 0xff) / 255.0f, (colour & 0xff) / 255.0f};
    return ToHsl(rgb);
}

/** What the player has chosen, as it was when TakeColours was last called: a file's pictures can change on another thread. */
struct Chosen {
    int64_t slots[cosmetics::kSlots];  // 0xRRGGBB, or -1: the game's own
    s32 pick;
    bool hasLuigi;  // the second player is Luigi
    bool isGold;    // who is played wears the gold
};
std::mutex s_ChosenMutex;
Chosen s_Chosen = [] {
    Chosen chosen = {};
    std::fill(std::begin(chosen.slots), std::end(chosen.slots), -1);
    return chosen;
}();

Chosen GetChosen() {
    std::lock_guard<std::mutex> lock(s_ChosenMutex);
    return s_Chosen;
}

LineColour GetLineColour(int64_t colour) {
    if (colour < 0) {
        return {LineColour::ORIGINAL, {}};
    }
    if ((colour & cosmetics::kInkAuto) != 0) {
        return {LineColour::OF_PARTS, {}};
    }
    return {LineColour::ONE, Unpack(static_cast<u32>(colour))};
}

/** How much a pixel belongs to the part, 0 to 1. */
float GetWeight(const Range& range, const Hsl& pixel) {
    if (range.isGrey) {
        return (1.0f - Ramp(pixel.saturation, range.saturation, range.saturation + 0.08f)) *
               (1.0f - Ramp(pixel.lightness, range.lightest, range.lightest + 0.08f)) *
               Ramp(pixel.lightness, range.darkest - 0.06f, range.darkest);
    }
    return (1.0f - Ramp(fabsf(GetTurn(range.hue, pixel.hue)), range.reach, range.reach + range.soft)) *
           (1.0f - Ramp(pixel.lightness, range.lightest, range.lightest + 0.04f)) *
           Ramp(pixel.saturation, range.saturation - 0.1f, range.saturation) * Ramp(pixel.lightness, range.darkest - 0.06f, range.darkest);
}

/** The pixel in the new colour. Its shading stays: as much lighter or darker than the part as it was, and dark edges dark. */
Hsl Move(const Hsl& pixel, const Hsl& usual, const Hsl& to) {
    const float lightness = std::min(std::max(to.lightness + (pixel.lightness - usual.lightness) * 0.8f, 0.0f), 1.0f);
    // What counts as a dark edge depends on how dark the part itself is.
    const float scale = std::min(usual.lightness / 0.52f, 1.0f);
    const float edge = 1.0f - Ramp(pixel.lightness, 0.2f * scale, 0.45f * scale);
    if (usual.saturation < 0.12f) {
        // A white or grey part has only its shading to keep.
        return {to.hue, to.saturation, std::min(lightness, lightness + (pixel.lightness - lightness) * edge)};
    }
    return {to.hue + GetTurn(usual.hue, pixel.hue) * 0.25f,
            std::min(to.saturation * (0.7f + 0.3f * std::min(pixel.saturation / usual.saturation, 1.5f)), 1.0f),
            std::min(lightness, lightness + (pixel.lightness - lightness) * edge)};
}

/** The pixel of a menu page in the one colour. How light it is stays nearly as it was, so that the texts can be read. */
Hsl Tint(const Hsl& pixel, const Hsl& usual, const Hsl& to) {
    const float lightness = pixel.lightness + (to.lightness - usual.lightness) * 0.4f * std::min(pixel.lightness * 2.0f, 1.0f);
    return {to.hue, std::min(pixel.saturation * std::min(to.saturation / usual.saturation, 1.3f), 1.0f),
            std::min(std::max(lightness, 0.0f), 1.0f)};
}

/** Where a pixel is in its picture, from 0 to 1 across and down. */
struct Place {
    float x, y;
};

/** The part a pixel (red, green, blue) belongs to most, and how much; PART_COUNT if to none. */
PartId FindPart(const u8* pixel, const std::vector<Range>& ranges, float* weight, const Place& place) {
    *weight = 0.0f;
    // Grey, white and black are no part, but for gloves and the like, and most of the pixels.
    const s32 high = std::max({pixel[0], pixel[1], pixel[2]}), low = std::min({pixel[0], pixel[1], pixel[2]});
    if (high - low < 10 && std::none_of(ranges.begin(), ranges.end(), [](const Range& range) { return range.isGrey; })) {
        return PART_COUNT;
    }
    const float rgb[3] = {pixel[0] / 255.0f, pixel[1] / 255.0f, pixel[2] / 255.0f};
    const Hsl hsl = ToHsl(rgb);
    PartId part = PART_COUNT;
    for (const Range& range : ranges) {
        if (range.right != 0.0f && (place.x < range.left || place.x >= range.right || place.y < range.top || place.y >= range.bottom)) {
            continue;
        }
        const float found = GetWeight(range, hsl);
        if (found > *weight) {
            *weight = found;
            part = range.part;
        }
    }
    return part;
}

/** Moves one pixel (red, green, blue) if it belongs to a part with a new colour. */
bool ChangePixel(u8* pixel, const std::vector<Range>& ranges, const Colours& colours, const Place& place = {}) {
    float weight = 0.0f;
    const PartId part = FindPart(pixel, ranges, &weight, place);
    if (part == PART_COUNT || !colours.isOn[part]) {
        return false;
    }
    const float rgb[3] = {pixel[0] / 255.0f, pixel[1] / 255.0f, pixel[2] / 255.0f};
    float moved[3];
    ToRgb((part == PART_MENU ? Tint : Move)(ToHsl(rgb), PARTS[part].usual, colours.to[part]), moved);
    for (s32 c = 0; c < 3; c++) {
        pixel[c] = static_cast<u8>(std::min(std::max((rgb[c] + (moved[c] - rgb[c]) * weight) * 255.0f + 0.5f, 0.0f), 255.0f));
    }
    return true;
}

/** The line beside a part with a new colour, by Paper Cut's rule: the game's own line, moved as the part has moved. */
Hsl GetLineOfPart(const Hsl& line, const Hsl& usual, const Hsl& to) {
    const auto toTheirs = [](const Hsl& hsl) { return cosmetics::Hsl{hsl.hue, hsl.saturation, hsl.lightness}; };
    const cosmetics::Hsl ink = cosmetics::relInk(toTheirs(line), toTheirs(usual), toTheirs(to));
    return {ink.h, ink.s, ink.l};
}

/** Changes the parts and the line in one piece of a character. False: nothing has changed. */
bool ChangePicture(outline::Picture* picture, const std::vector<Range>& ranges, const Colours& colours, const Outline& outline,
                   const LineColour& lineColour, s32 widest) {
    const std::vector<outline::Line> lines = lineColour.kind != LineColour::ORIGINAL
                                                 ? outline::Find(*picture, outline.brightest, widest)
                                                 : std::vector<outline::Line>(picture->pixels.size() / 4, {0, {}, -1});
    const auto getPlace = [&](s32 i) -> Place {
        return {(i % picture->width + 0.5f) / picture->width, (i / picture->width + 0.5f) / picture->height};
    };
    const std::vector<u8> before = picture->pixels;
    // The part beside a line. The nearest pixel can still be half line; then the ones a little further in say it.
    const auto findPartInside = [&](s32 inside, float* weight) {
        PartId part = FindPart(&before[inside * 4], ranges, weight, getPlace(inside));
        const u8* nearest = &before[inside * 4];
        const s32 x = inside % picture->width, y = inside / picture->width;
        for (s32 reach = 1; reach <= 3 && *weight < 0.5f && std::max({nearest[0], nearest[1], nearest[2]}) <= outline.brightest + 60; reach++) {
            for (s32 v = std::max(y - reach, 0); v <= std::min(y + reach, picture->height - 1) && *weight < 0.5f; v++) {
                for (s32 u = std::max(x - reach, 0); u <= std::min(x + reach, picture->width - 1) && *weight < 0.5f; u++) {
                    const s32 i = v * picture->width + u;
                    if (lines[i].weight == 0 && before[i * 4 + 3] != 0) {
                        part = FindPart(&before[i * 4], ranges, weight, getPlace(i));
                    }
                }
            }
        }
        return part;
    };
    bool isChanged = false;
    for (size_t i = 0; i < lines.size(); i++) {
        u8* const pixel = &picture->pixels[i * 4];
        const outline::Line& line = lines[i];
        // A line on its way to an inside that changes as well: first the inside's share, then the line's.
        if (line.weight != 255 && pixel[3] != 0) {
            isChanged |= ChangePixel(pixel, ranges, colours, getPlace(i));
        }
        if (line.weight == 0) {
            continue;
        }
        Hsl to = lineColour.to;
        const float own[3] = {line.colour[0] / 255.0f, line.colour[1] / 255.0f, line.colour[2] / 255.0f};
        if (lineColour.kind == LineColour::OF_PARTS) {
            float weight = 0.0f;
            const PartId part = line.inside < 0 ? PART_COUNT : findPartInside(line.inside, &weight);
            if (part == PART_COUNT || !colours.isOn[part] || weight < 0.5f) {
                continue;
            }
            to = GetLineOfPart(ToHsl(own), PARTS[part].usual, colours.to[part]);
        }
        float rgb[3];
        ToRgb(to, rgb);
        for (s32 c = 0; c < 3; c++) {
            const float moved = pixel[c] + (rgb[c] - own[c]) * line.weight;
            pixel[c] = static_cast<u8>(std::min(std::max(moved + 0.5f, 0.0f), 255.0f));
        }
        isChanged = true;
    }
    return isChanged;
}

// In all kinds of pictures the blocks of all sizes lie one after the other, and each is changed for itself, so that their
// order does not matter. Between them there is nothing but zeros.

/** The pictures of the characters. */
void ChangeBc7(u8* data, size_t size, const std::vector<Range>& ranges, const Colours& colours) {
    static const u8 NOTHING[16] = {};
    for (u8* end = data + size / 16 * 16; data < end; data += 16) {
        bc7::Block block;
        if (memcmp(data, NOTHING, sizeof(NOTHING)) == 0 || !bc7::Read(data, &block)) {
            continue;
        }
        bool isChanged = false;
        for (u8* pixel : block.pixels) {
            isChanged |= pixel[3] != 0 && ChangePixel(pixel, ranges, colours);
        }
        if (isChanged) {
            bc7::Write(block, data);
        }
    }
}

/** How far into the picture's data the block at a place is, for blocks of `size` bytes: the data lies in pieces of 64 bytes by 8 rows. */
size_t GetBlockOffset(s32 column, s32 row, s32 columns, s32 pieces, s32 size = 16) {
    const size_t x = column * size, across = (columns * size + 63) / 64;
    return (row / (8 * pieces) * across + x / 64) * 512 * pieces + row % (8 * pieces) / 8 * 512 + x % 64 / 32 * 256 + row % 8 / 2 * 64 +
           x % 32 / 16 * 32 + row % 2 * 16 + x % 16;
}

/** The pictures of a character whose line changes too: every size as a whole, because a line is known by its shape. */
void ChangeBc7WithLine(u8* const* levels, s32 levelCount, s32 width, s32 height, s32 pieces, const std::vector<Range>& ranges,
                       const Colours& colours, const Outline& outline, const LineColour& lineColour) {
    // Of a picture 300 pixels wide, a line is at most about 20, where two meet.
    const s32 widest = std::max(std::max(width, height) / 14, 16);
    for (s32 level = 0; level < levelCount; level++) {
        const s32 levelWidth = std::max(width >> level, 1), levelHeight = std::max(height >> level, 1);
        const s32 columns = (levelWidth + 3) / 4, rows = (levelHeight + 3) / 4;
        while (pieces > 1 && rows <= 8 * (pieces / 2)) {
            pieces /= 2;
        }
        outline::Picture picture = {columns * 4, rows * 4, std::vector<u8>(columns * rows * 64)};
        std::vector<bc7::Block> blocks(columns * rows);
        std::vector<u8> isRead(columns * rows);
        const auto forEachRow = [&](s32 block, auto&& run) {
            for (s32 y = 0; y < 4; y++) {
                run(&picture.pixels[((block / columns * 4 + y) * picture.width + block % columns * 4) * 4], blocks[block].pixels[y * 4]);
            }
        };
        for (s32 block = 0; block < columns * rows; block++) {
            const u8* data = levels[level] + GetBlockOffset(block % columns, block / columns, columns, pieces);
            isRead[block] = bc7::Read(data, &blocks[block]);
            if (isRead[block] != 0) {
                forEachRow(block, [](u8* inPicture, u8* inBlock) { memcpy(inPicture, inBlock, 16); });
            }
        }
        if (!ChangePicture(&picture, ranges, colours, outline, lineColour, std::max(widest >> level, 2))) {
            continue;
        }
        for (s32 block = 0; block < columns * rows; block++) {
            bool isSame = true;
            forEachRow(block, [&](u8* inPicture, u8* inBlock) {
                isSame = isSame && memcmp(inPicture, inBlock, 16) == 0;
                memcpy(inBlock, inPicture, 16);
            });
            if (!isSame && isRead[block] != 0) {
                bc7::Write(blocks[block], levels[level] + GetBlockOffset(block % columns, block / columns, columns, pieces));
            }
        }
    }
}

// The upper byte of the format; the lower says linear or sRGB.
const u32 FORMAT_BC1 = 0x1a, FORMAT_BC3 = 0x1c, FORMAT_BC7 = 0x20;

/** Runs `run(left, top, data)` for each block of one size of a picture. */
template <class T>
void ForEachBlock(const Image& image, s32 level, T&& run) {
    const auto getColumns = [&](s32 l) { return (std::max(image.width >> l, 1) + 3) / 4; };
    const auto getRows = [&](s32 l) { return (std::max(image.height >> l, 1) + 3) / 4; };
    s32 pieces = image.pieces;
    for (s32 l = 0; l <= level; l++) {
        while (pieces > 1 && getRows(l) <= 8 * (pieces / 2)) {
            pieces /= 2;
        }
    }
    for (s32 row = 0; row < getRows(level); row++) {
        for (s32 column = 0; column < getColumns(level); column++) {
            run(column * 4, row * 4, image.levels[level] + GetBlockOffset(column, row, getColumns(level), pieces, image.format == FORMAT_BC1 ? 8 : 16));
        }
    }
}

/** The average colour of the piece of a picture between two places, each from 0 to 1. Clear pixels count for less. */
void Average(const png::Picture& picture, float left, float top, float right, float bottom, u8* pixel) {
    const s32 x0 = std::min(static_cast<s32>(left * picture.width), picture.width - 1), y0 = std::min(static_cast<s32>(top * picture.height), picture.height - 1);
    const s32 x1 = std::min(std::max(static_cast<s32>(ceilf(right * picture.width)), x0 + 1), picture.width);
    const s32 y1 = std::min(std::max(static_cast<s32>(ceilf(bottom * picture.height)), y0 + 1), picture.height);
    float sum[4] = {}, all = 0.0f;
    for (s32 y = y0; y < y1; y++) {
        const float down = std::min(y + 1.0f, bottom * picture.height) - std::max<float>(y, top * picture.height);
        for (s32 x = x0; x < x1; x++) {
            const float share = std::max(down * (std::min(x + 1.0f, right * picture.width) - std::max<float>(x, left * picture.width)), 1e-4f);
            const u8* from = &picture.pixels[(static_cast<size_t>(y) * picture.width + x) * 4];
            for (s32 c = 0; c < 3; c++) {
                sum[c] += from[c] * from[3] * share;
            }
            sum[3] += from[3] * share;
            all += share;
        }
    }
    for (s32 c = 0; c < 3; c++) {
        pixel[c] = sum[3] > 0.0f ? static_cast<u8>(std::min(sum[c] / sum[3] + 0.5f, 255.0f)) : 0;
    }
    pixel[3] = static_cast<u8>(std::min(sum[3] / all + 0.5f, 255.0f));
}

/** Puts a picture of any size in the place of another, in all its sizes. */
void Paint(const png::Picture& picture, const Image& image) {
    for (s32 level = 0; level < static_cast<s32>(image.levels.size()); level++) {
        const s32 width = std::max(image.width >> level, 1), height = std::max(image.height >> level, 1);
        ForEachBlock(image, level, [&](s32 left, s32 top, u8* data) {
            bc7::Block block;
            for (s32 i = 0; i < 16; i++) {
                const s32 x = std::min(left + i % 4, width - 1), y = std::min(top + i / 4, height - 1);
                Average(picture, static_cast<float>(x) / width, static_cast<float>(y) / height, (x + 1.0f) / width, (y + 1.0f) / height,
                        block.pixels[i]);
            }
            if (image.format == FORMAT_BC3) {
                bc3::Write(block.pixels, data);
            } else if (image.format == FORMAT_BC1) {
                bc3::WriteColours(block.pixels, data);
            } else {
                bc7::Write(block, data);
            }
        });
    }
}

/** Changes the two colours, red 5, green 6 and blue 5 bits each, that the pixels of a block lie between. */
bool ChangeEnds(u8* ends, const std::vector<Range>& ranges, const Colours& colours) {
    bool isChanged = false;
    for (s32 i = 0; i < 2; i++) {
        u8* const at = ends + 2 * i;
        const u32 packed = at[0] | at[1] << 8;
        u8 pixel[3] = {static_cast<u8>((packed >> 11) * 255 / 31), static_cast<u8>((packed >> 5 & 63) * 255 / 63),
                       static_cast<u8>((packed & 31) * 255 / 31)};
        if (ChangePixel(pixel, ranges, colours)) {
            const u32 changed = (pixel[0] * 31 + 127) / 255 << 11 | (pixel[1] * 63 + 127) / 255 << 5 | (pixel[2] * 31 + 127) / 255;
            at[0] = static_cast<u8>(changed);
            at[1] = static_cast<u8>(changed >> 8);
            isChanged = true;
        }
    }
    return isChanged;
}

/** Pictures without transparency: eight bytes a block. Which of the two colours is the greater number says how to read it. */
void ChangeBc1(u8* data, size_t size, const std::vector<Range>& ranges, const Colours& colours) {
    for (u8* end = data + size / 8 * 8; data < end; data += 8) {
        const auto isFirstGreater = [&] { return (data[0] | data[1] << 8) > (data[2] | data[3] << 8); };
        const bool wasFirstGreater = isFirstGreater();
        if (!ChangeEnds(data, ranges, colours) || isFirstGreater() == wasFirstGreater) {
            continue;
        }
        if (data[0] == data[2] && data[1] == data[3]) {
            // One colour is left, and all pixels take it.
            memset(data + 4, 0, 4);
            continue;
        }
        std::swap(data[0], data[2]);
        std::swap(data[1], data[3]);
        for (s32 i = 4; i < 8; i++) {
            // With four colours 0 and 1 change places, and 2 and 3; with three only 0 and 1.
            const u8 upper = data[i] >> 1 & 0x55;
            data[i] ^= wasFirstGreater ? 0x55 : static_cast<u8>(0x55 & ~upper);
        }
    }
}

/** The pictures of the status bar: after eight bytes of transparency two colours, between which all pixels of the block lie. */
void ChangeBc3(u8* data, size_t size, const std::vector<Range>& ranges, const Colours& colours, bool (*isKept)(size_t offset)) {
    for (size_t offset = 0; offset + 16 <= size; offset += 16) {
        if (isKept != nullptr && isKept(offset)) {
            continue;
        }
        ChangeEnds(data + offset + 8, ranges, colours);
    }
}

/** Whether the block at `offset` of the FP banner is a part of the flower's face. */
bool IsInFlowerFace(size_t offset) {
    // The picture is 374 by 130 pixels. In memory it lies in pieces of 64 bytes by 8 rows of blocks, 24 beside each other
    // and four on top of each other before the next beside them.
    const size_t piece = offset / 512, inPiece = offset % 512;
    const size_t column = piece / 4 % 24 * 4 + (inPiece / 256 * 2 | (inPiece / 32 & 1));
    const size_t row = (piece / 96 * 4 + piece % 4) * 8 + ((inPiece / 64 & 3) * 2 | (inPiece / 16 & 1));
    const float x = column * 4.0f + 2.0f - 74.0f, y = row * 4.0f + 2.0f - 58.0f;
    return x * x + y * y < 21.0f * 21.0f;
}

bool Contains(const char* name, const char* part) { return strstr(name, part) != nullptr; }

/** Whether a texture of Mario's is a hammer and not Mario with it. */
bool IsHammer(const char* name) {
    return Contains(name, "Hammer") && !Contains(name, "HammerFB_Arm") && !Contains(name, "HammerFB_Body") &&
           !Contains(name, "HammerFB_Face") && !Contains(name, "HammerFB_pose") && !Contains(name, "Hammer_PoseAnm");
}

/** What of the texture `name` in one of Mario's files can change, if anything. */
const Range* FindMarioRanges(const char* name, size_t* count) {
    // Hammers, shoes, ears, tears and what he holds have the colours of the parts and are none.
    for (const char* other : {"Foot", "Ear", "HandItem", "Tear", "tear", "Title", "Shadow", "shadow", "Bellows", "Eye", "_gold"}) {
        if (Contains(name, other)) {
            return nullptr;
        }
    }
    if (IsHammer(name)) {
        return nullptr;
    }
    const bool isFace = Contains(name, "Face");
    *count = isFace ? sizeof(MARIO_FACE) / sizeof(MARIO_FACE[0]) : sizeof(MARIO) / sizeof(MARIO[0]);
    return isFace ? MARIO_FACE : MARIO;
}

/** Whether the texture is a piece of the character with a line round it. */
bool HasLine(const Outline& outline, bool isMario, const char* name) {
    if (!isMario) {
        return !IsInWords(outline.others, name, true);
    }
    for (const char* other : {"HandItem", "Tear", "tear", "Title", "Shadow", "shadow", "Eye", "_gold"}) {
        if (Contains(name, other)) {
            return false;
        }
    }
    return !IsHammer(name);
}

/** What of a texture of the look can change. */
std::vector<Range> FindRanges(const Look& look, const char* name) {
    std::vector<Range> ranges;
    if (IsMario(look)) {
        size_t count = 0;
        const Range* found = FindMarioRanges(name, &count);
        return found != nullptr ? std::vector<Range>(found, found + count) : ranges;
    }
    for (size_t i = 0; i < look.count; i++) {
        if (IsInWords(look.ranges[i].textures, name, true)) {
            ranges.push_back(look.ranges[i]);
        }
    }
    return ranges;
}

/** The picture of the one played in the place of one of Mario's, or null. */
const png::Picture* FindFace(const Style& style, const Image& image) {
    return image.format == FORMAT_BC3 || image.format == FORMAT_BC7 || image.format == FORMAT_BC1 ? faces::Find(style.faces.get(), image.file, image.name) : nullptr;
}

/** What changes in a texture, and how. */
struct Plan {
    std::vector<Range> ranges;
    bool isLineOn, isByPlace;
};
Plan GetPlan(const Look& look, const Style& style, const Image& image) {
    Plan plan = {FindRanges(look, image.name), false, false};
    // All of them stay as long as one is needed, since a part that keeps its colour has to keep its pixels too.
    if (std::none_of(plan.ranges.begin(), plan.ranges.end(), [&](const Range& range) { return style.colours.isOn[range.part]; })) {
        plan.ranges.clear();
    }
    plan.isLineOn = image.format == FORMAT_BC7 && style.line.kind != LineColour::ORIGINAL &&
                    (style.line.kind == LineColour::ONE || !plan.ranges.empty()) && HasLine(*look.outline, IsMario(look), image.name);
    plan.isByPlace = image.format == FORMAT_BC7 &&
                     std::any_of(plan.ranges.begin(), plan.ranges.end(), [](const Range& range) { return range.right != 0.0f; });
    return plan;
}

}  // namespace

bool LineColour::operator==(const LineColour& other) const { return kind == other.kind && (kind != ONE || to == other.to); }

bool Style::operator==(const Style& other) const {
    if (skin != other.skin || faces != other.faces || isGold != other.isGold) {
        return false;
    }
    for (s32 i = 0; i < PART_COUNT; i++) {
        if (colours.isOn[i] != other.colours.isOn[i] || (colours.isOn[i] && !(colours.to[i] == other.colours.to[i]))) {
            return false;
        }
    }
    return line == other.line;
}

const Look* FindLook(const char* fileName) {
    // Mario's files, the sets with an emblem and those of single scenes too: "MAR", "MAR_Back", "MAR.M", "MARD".
    if (strncmp(fileName, "MAR", 3) == 0 &&
        (fileName[3] == '\0' || fileName[3] == '_' || fileName[3] == '.' || strcmp(fileName, "MARD") == 0)) {
        return strcmp(fileName, "MAR_Back") == 0 ? &LOOK_MARIO_BACK : &LOOK_MARIO;
    }
    for (const Look& look : LOOKS) {
        if (IsInWords(look.files, fileName, false)) {
            return &look;
        }
    }
    return nullptr;
}

void TakeColours() {
    TakeSkinChoices();
    Chosen chosen;
    for (int slot = 0; slot < cosmetics::kSlots; slot++) {
        chosen.slots[slot] = cosmetics::slotColour(slot);
    }
    // The cape has the mask's colour as long as it has none of its own.
    if (chosen.slots[PORT_COSMETIC_MOWZ_CAPE] < 0) {
        chosen.slots[PORT_COSMETIC_MOWZ_CAPE] = chosen.slots[PORT_COSMETIC_MOWZ_MASK];
    }
    chosen.pick = portPlayAs();
    chosen.hasLuigi = portBrothersOn() != 0;
    chosen.isGold = features::IsInGame() && pouch::g_PouchData != nullptr &&
                    (portGoldLookOn() != 0 || pouch::g_PouchData->equipCheckBadge("ITEM_BADGE_SUPER_EMBLEM_GOLD") > 0);
    {
        std::lock_guard<std::mutex> lock(s_ChosenMutex);
        s_Chosen = chosen;
    }
    const Look* const played = std::find_if(std::begin(LOOKS), std::end(LOOKS), [&](const Look& look) { return look.pick != 0 && look.pick == chosen.pick; });
    faces::Take(chosen.pick, played != std::end(LOOKS) ? GetStyle(*played) : Style{});
}

Style GetStyle(const Look& look) {
    Style style = {};
    const Chosen chosen = GetChosen();
    if (look.pick != 0 && chosen.pick != look.pick && !(look.pick == PORT_PLAY_AS_LUIGI && chosen.hasLuigi)) {
        return style;
    }
    // Mario's paper turns gold by itself (gold_look); the others' can't, so their pictures do.
    style.isGold = chosen.isGold && look.pick != 0 && look.pick == chosen.pick;
    for (const char* file = look.files; *file != '\0' && style.faces == nullptr;) {
        const size_t length = strcspn(file, " ");
        if (faces::HasFaces(std::string(file, length).c_str())) {
            style.faces = strncmp(file, "SaveSlot", length) == 0 ? faces::GetCards() : faces::Get();
        }
        file += length + strspn(file + length, " ");
    }
    const bool isLuigi = &look == &LOOK_MARIO_BACK && chosen.pick == PORT_PLAY_AS_LUIGI;
    const Outline* const outline = isLuigi ? &OUTLINE_LUIGI : look.outline;
    if (outline != nullptr && !isLuigi) {
        style.skin = GetSkin(outline->who);
    }
    const auto take = [&](PartId part) {
        const int64_t colour = chosen.slots[PARTS[part].slot];
        if (colour >= 0) {
            style.isAnyOn = true;
            style.colours.isOn[part] = true;
            style.colours.to[part] = Unpack(static_cast<u32>(colour));
        }
    };
    if (isLuigi) {
        for (const auto& [mario, luigi] : {std::pair(PART_CAP, PART_LUIGI_CAP), std::pair(PART_OVERALLS, PART_LUIGI_OVERALLS)}) {
            const int64_t colour = chosen.slots[PARTS[luigi].slot];
            style.isAnyOn = style.colours.isOn[mario] = true;
            style.colours.to[mario] = colour >= 0 ? Unpack(static_cast<u32>(colour)) : PARTS[luigi].usual;
        }
    } else if (IsMario(look)) {
        take(PART_CAP);
        take(PART_OVERALLS);
    }
    for (size_t i = 0; i < look.count; i++) {
        take(look.ranges[i].part);
    }
    if (outline != nullptr) {
        style.line = GetLineColour(chosen.slots[outline->slot]);
        if (style.line.kind == LineColour::OF_PARTS && !style.isAnyOn) {
            style.line.kind = LineColour::ORIGINAL;
        }
    }
    return style;
}

namespace {

bool IsGolden(const Style& style, const Image& image) {
    return style.isGold && image.format == FORMAT_BC7 && !IsInWords("Title Shadow Effect Tear", image.name, true);
}

void MakeGolden(const Image& image) {
    png::Picture picture;
    if (ReadPicture(image, &picture)) {
        portGoldPaint(picture.pixels, picture.width, picture.height);
        Paint(picture, image);
    }
}

/** All that changes but the gold. */
void ChangeColours(const Look& look, const Style& style, const Image& image);
bool CanChangeColours(const Look& look, const Style& style, const Image& image);

}  // namespace

const char* GetWho(const Look& look) { return look.outline != nullptr ? look.outline->who : nullptr; }

bool CanChange(const Look& look, const Style& style, const Image& image) {
    return IsGolden(style, image) || CanChangeColours(look, style, image);
}

void Change(const Look& look, const Style& style, const Image& image) {
    ChangeColours(look, style, image);
    if (IsGolden(style, image)) {
        MakeGolden(image);
    }
}

namespace {

bool CanChangeColours(const Look& look, const Style& style, const Image& image) {
    if (FindFace(style, image) != nullptr || (image.format == FORMAT_BC7 && FindSkinPicture(style.skin.get(), image) != nullptr)) {
        return true;
    }
    if (!style.isAnyOn && style.line.kind == LineColour::ORIGINAL) {
        return false;
    }
    const Plan plan = GetPlan(look, style, image);
    return plan.isLineOn || (!plan.ranges.empty() && (image.format == FORMAT_BC7 || image.format == FORMAT_BC3 || image.format == FORMAT_BC1));
}

void ChangeColours(const Look& look, const Style& style, const Image& image) {
    if (!CanChangeColours(look, style, image)) {
        return;
    }
    if (const png::Picture* const face = FindFace(style, image)) {
        Paint(*face, image);
        return;
    }
    // A picture of a skin has the colours its maker gave it.
    png::Picture picture;
    const std::filesystem::path* file = image.format == FORMAT_BC7 ? FindSkinPicture(style.skin.get(), image) : nullptr;
    if (file != nullptr && png::Read(*file, &picture)) {
        Paint(picture, image);
        return;
    }
    const Plan plan = GetPlan(look, style, image);
    if (plan.isLineOn || plan.isByPlace) {
        ChangeBc7WithLine(image.levels.data(), static_cast<s32>(image.levels.size()), image.width, image.height, image.pieces, plan.ranges,
                          style.colours, look.outline != nullptr ? *look.outline : OUTLINE_MARIO,
                          plan.isLineOn ? style.line : LineColour{LineColour::ORIGINAL, {}});
    } else if (image.format == FORMAT_BC7) {
        ChangeBc7(image.levels[0], image.size, plan.ranges, style.colours);
    } else if (image.format == FORMAT_BC1) {
        ChangeBc1(image.levels[0], image.size, plan.ranges, style.colours);
    } else {
        const bool hasFace = strcmp(image.name, "Status_Base_Fp") == 0;
        ChangeBc3(image.levels[0], image.size, plan.ranges, style.colours, hasFace ? IsInFlowerFace : nullptr);
    }
}

}  // namespace

void ChangePicture(const char* file, const Style& style, const char* name, png::Picture* picture) {
    const Look* const look = FindLook(file);
    if (look == nullptr) {
        return;
    }
    Image image = {};
    image.file = file;
    image.name = name;
    image.format = FORMAT_BC7;
    if (const std::filesystem::path* const path = FindSkinPicture(style.skin.get(), image)) {
        png::Picture other;
        if (png::Read(*path, &other)) {
            *picture = other;
            return;
        }
    }
    const Plan plan = GetPlan(*look, style, image);
    if (plan.ranges.empty() && !plan.isLineOn) {
        return;
    }
    outline::Picture changed = {picture->width, picture->height, picture->pixels};
    ChangePicture(&changed, plan.ranges, style.colours, look->outline != nullptr ? *look->outline : OUTLINE_MARIO,
                  plan.isLineOn ? style.line : LineColour{LineColour::ORIGINAL, {}}, std::max(std::max(picture->width, picture->height) / 14, 16));
    picture->pixels = changed.pixels;
}

bool ReadPicture(const Image& image, png::Picture* picture) {
    if (image.format != FORMAT_BC7) {
        return false;
    }
    picture->width = image.width;
    picture->height = image.height;
    picture->pixels.assign(static_cast<size_t>(image.width) * image.height * 4, 0);
    bool isRead = true;
    ForEachBlock(image, 0, [&](s32 left, s32 top, u8* data) {
        bc7::Block block;
        isRead = isRead && bc7::Read(data, &block);
        for (s32 i = 0; isRead && i < 16; i++) {
            const s32 x = left + i % 4, y = top + i / 4;
            if (x < image.width && y < image.height) {
                memcpy(&picture->pixels[(static_cast<size_t>(y) * image.width + x) * 4], block.pixels[i], 4);
            }
        }
    });
    return isRead;
}

}  // namespace wardrobe
}  // namespace pce
