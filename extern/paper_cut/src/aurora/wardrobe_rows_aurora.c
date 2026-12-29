/* The Start menu's Wardrobe, its rows (core/include/port/wardrobe_rows.h): what there is to choose, in what order, each
 * row's value and note, and what left, right and A do to it. The page itself, who stands on its stage and how it is
 * drawn, is the game's (the GameCube's: port/src/aurora/wardrobe_aurora.c). */
/* the Start menu's statics in a block of their own, the second screen's menu's while it runs (port/companion_section.h) */
#define PORT_SECTION_MENU
#include "port/companion_section.h"
#include "port/brothers.h"
#include "port/char_pack.h"
#include "port/cosmetics.h"
#include "port/costume.h"
#include "port/gold_look.h"
#include "port/labs.h"
#include "port/luigi.h"
#include "port/pause_forms.h"
#include "port/peach_hair.h"
#include "port/play_as_picks.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/wardrobe_looks.h"
#include "port/wardrobe_rows.h"
#include <stdio.h>
#include <string.h>

/* the Play as pick's own rows (the heading, its looks, then each of its
 * slots, portCosmeticsSlotPick, by their short labels), then these */
static const struct {
    int slot;
    const char* label;
} kPickParts[] = {
    {PORT_COSMETIC_CAP, "Cap and shirt"},
    {PORT_COSMETIC_OVERALLS, "Overalls"},
    {PORT_COSMETIC_MARIO_OUTLINE, "Outline"},
    {PORT_COSMETIC_LUIGI_CAP, "Cap and shirt"},
    {PORT_COSMETIC_LUIGI_OVERALLS, "Overalls"},
    {PORT_COSMETIC_LUIGI_OUTLINE, "Outline"},
    {PORT_COSMETIC_PEACH_DRESS, "Dress"},
    {PORT_COSMETIC_PEACH_CROWN, "Crown"},
    {PORT_COSMETIC_PEACH_HAIR, "Hair"},
    {PORT_COSMETIC_PEACH_GLOVES, "Gloves"},
    {PORT_COSMETIC_PEACH_EARRINGS, "Earrings"},
    {PORT_COSMETIC_PEACH_SHOES, "Shoes"},
    {PORT_COSMETIC_PEACH_OUTLINE, "Outline"},
    {PORT_COSMETIC_BOWSER_SHELL, "Shell"},
    {PORT_COSMETIC_BOWSER_HAIR, "Hair"},
    {PORT_COSMETIC_BOWSER_SKIN, "Skin"},
    {PORT_COSMETIC_BOWSER_SPIKES, "Horns and spikes"},
    {PORT_COSMETIC_BOWSER_BRACELETS, "Bracelets"},
    {PORT_COSMETIC_BOWSER_OUTLINE, "Outline"},
};
static const char* const kPickNames[PORT_PLAY_AS_COUNT] = {"Mario", "Luigi", "Peach", "Bowser"};
static const char* const kLooksNotes[PORT_PLAY_AS_COUNT] = {
    "Mario as his brother or his rivals, in one press.",
    "Luigi as his brother or his rivals, in one press.",
    NULL,
    NULL,
};

static const PortWardrobeRow kRest[] = {
    {PORT_WARD_HEADING, 0, "Partners", NULL, PORT_WARD_SHOW_PARTNER, 1, 0},
    {PORT_WARD_SUBHEADING, 0, "Goombella", NULL, PORT_WARD_SHOW_PARTNER, 1, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_PARTNER, "Hair", NULL, PORT_WARD_SHOW_PARTNER, 1, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_GOOMBELLA_HELMET, "Helmet", NULL, PORT_WARD_SHOW_PARTNER, 1, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_GOOMBELLA_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 1, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 1, 1},
    {PORT_WARD_SUBHEADING, 0, "Koops", NULL, PORT_WARD_SHOW_PARTNER, 2, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_KOOPS_SHELL, "Shell", NULL, PORT_WARD_SHOW_PARTNER, 2, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_KOOPS_HOODIE, "Hoodie", NULL, PORT_WARD_SHOW_PARTNER, 2, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_KOOPS_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 2, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 2, 1},
    {PORT_WARD_SUBHEADING, 0, "Flurrie", NULL, PORT_WARD_SHOW_PARTNER, 5, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_FLURRIE_HAIR, "Hair", NULL, PORT_WARD_SHOW_PARTNER, 5, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_FLURRIE_DRESS, "Dress", NULL, PORT_WARD_SHOW_PARTNER, 5, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_FLURRIE_JEWELRY, "Jewelry", NULL, PORT_WARD_SHOW_PARTNER, 5, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_FLURRIE_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 5, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 5, 1},
    {PORT_WARD_SUBHEADING, 0, "Yoshi", NULL, PORT_WARD_SHOW_PARTNER, 4, 0},
    {PORT_WARD_YOSHI, 0, "Colour", NULL, PORT_WARD_SHOW_PARTNER, 4, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_YOSHI_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 4, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 4, 1},
    {PORT_WARD_SUBHEADING, 0, "Vivian", NULL, PORT_WARD_SHOW_PARTNER, 6, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_VIVIAN, "Body", NULL, PORT_WARD_SHOW_PARTNER, 6, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_VIVIAN_HAT, "Hat", NULL, PORT_WARD_SHOW_PARTNER, 6, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_VIVIAN_HAIR, "Hair", NULL, PORT_WARD_SHOW_PARTNER, 6, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_VIVIAN_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 6, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 6, 1},
    {PORT_WARD_SUBHEADING, 0, "Bobbery", NULL, PORT_WARD_SHOW_PARTNER, 3, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_BOBBERY_BODY, "Body", NULL, PORT_WARD_SHOW_PARTNER, 3, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_BOBBERY_FUSE, "Fuse", NULL, PORT_WARD_SHOW_PARTNER, 3, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_BOBBERY_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 3, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 3, 1},
    {PORT_WARD_SUBHEADING, 0, "Ms. Mowz", NULL, PORT_WARD_SHOW_PARTNER, 7, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_MOWZ_MASK, "Mask", NULL, PORT_WARD_SHOW_PARTNER, 7, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_MOWZ_CAPE, "Cape", NULL, PORT_WARD_SHOW_PARTNER, 7, 1},
    {PORT_WARD_SLOT, PORT_COSMETIC_MOWZ_OUTLINE, "Outline", NULL, PORT_WARD_SHOW_PARTNER, 7, 1},
    {PORT_WARD_SKIN, 0, "Skin", NULL, PORT_WARD_SHOW_PARTNER, 7, 1},
    {PORT_WARD_HEADING, 0, "Stickers", NULL, PORT_WARD_SHOW_STICKER, 0, 0},
    {PORT_WARD_STICKER_KIND, 0, "Kind", "Partners' faces, items and enemies, unlocked as this file meets them.", PORT_WARD_SHOW_STICKER,
     0, 0},
    {PORT_WARD_STICKER, 0, "Sticker", "Left and right: the ones of this kind unlocked so far.", PORT_WARD_SHOW_STICKER, 0, 0},
    {PORT_WARD_STICK, 0, "Stick it here", "Sticks it where Mario stands, facing the camera. Kept with this save file.",
     PORT_WARD_SHOW_STICKER, 0, 0},
    {PORT_WARD_PEEL, 0, "Peel the nearest", "Takes the sticker nearest Mario off.", PORT_WARD_SHOW_STICKER, 0, 0},
    {PORT_WARD_HEADING, 0, "Status bar", NULL, PORT_WARD_SHOW_HUD, 0, 0},
    {PORT_WARD_THEME, 0, "Theme", "The banners and the menus in colours that go together. A part with its own keeps it.",
     PORT_WARD_SHOW_HUD, 0, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_HUD_HP, "HP banner", NULL, PORT_WARD_SHOW_HUD, 0, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_HUD_FP, "FP banner", NULL, PORT_WARD_SHOW_HUD, 0, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_HUD_SP, "Star Power banner", NULL, PORT_WARD_SHOW_HUD, 0, 0},
    {PORT_WARD_SLOT, PORT_COSMETIC_HUD_MENU, "Menus", NULL, PORT_WARD_SHOW_HUD, 0, 0},
    {PORT_WARD_PICKER, 0, "Colour picker...", "Each part's own colour: a swatch, or red, green and blue.", PORT_WARD_SHOW_MARIO, 0, 0},
};
/* the saved looks' rows, after the pick's */
static const PortWardrobeRow kLookRows[] = {
    {PORT_WARD_HEADING, 0, "Saved looks", NULL, PORT_WARD_SHOW_MARIO, 0, 0},
    {PORT_WARD_LOOK, 0, "Look", NULL, PORT_WARD_SHOW_MARIO, 0, 0},
    {PORT_WARD_LOOK_SAVE, 0, "Save this look", "Keeps every colour, the costume and who you play as under a new name.",
     PORT_WARD_SHOW_MARIO, 0, 0},
    {PORT_WARD_LOOK_OVER, 0, "Save over it", "The chosen look becomes the one worn now. Press {A} twice.", PORT_WARD_SHOW_MARIO, 0,
     0},
    {PORT_WARD_LOOK_RENAME, 0, "Rename", "Types the chosen look's name.", PORT_WARD_SHOW_MARIO, 0, 0},
    {PORT_WARD_LOOK_DELETE, 0, "Delete", "Deletes the chosen look. Press {A} twice.", PORT_WARD_SHOW_MARIO, 0, 0},
};
#define LOOK_ROWS ((int)(sizeof(kLookRows) / sizeof(kLookRows[0])))
#define REST ((int)(sizeof(kRest) / sizeof(kRest[0])))
#define PICK_PARTS (sizeof(kPickParts) / sizeof(kPickParts[0]))
_Static_assert(sizeof(kRest) / sizeof(kRest[0]) + 9 + LOOK_ROWS + 2 * PICK_PARTS <= PORT_WARDROBE_ROWS_MAX,
               "the header's room for the rows");

/* the rows now: the pick's, then the rest (made again when the pick changes) */
static PortWardrobeRow kRows[PORT_WARDROBE_ROWS_MAX];
static int sRows;
static int sRowsPick = -1;
static int sRowsBrother = -1; /* (and whether player 2's Luigi had rows) */
static int sLook = -1;        /* the saved look chosen (port/wardrobe_looks.h), -1 none */
static int sConfirm = -1;     /* a row whose A asked "again?" (Save over it, Delete): its second A does it */

static const char* const kHairNote =
    "Ponytail: her hair tied up as after her shower in the X-Naut Fortress, wherever she appears. Not on the "
    "remake look's models.";

/* Yoshi's seven, by the colour number the game gives him (pouchGetPartyColor) */
static const char* const kYoshiColours[7] = {"Green", "Red", "Blue", "Orange", "Pink", "Black", "White"};
static const unsigned kYoshiRgb[7] = {0x3CB43C, 0xE63228, 0x3C64E6, 0xF58C1E, 0xF58CC8, 0x3C3C46, 0xF0F0F0};
static const char* const kYoshiNote = "The colour he hatched in. This changes the game itself.";
static const char* const kYoshiLocked = "Not during online play or a replay.";
static const char* const kStepNote = "Left and right: the game's own, 13 colours, or Custom.";
/* a costume chosen that the pick can't wear (costume_pc.c's fits): not shown on them */
static const char* const kCostumeNoFit[PORT_PLAY_AS_COUNT] = {
    "This outfit doesn't fit Mario, so he doesn't wear it.",
    "This outfit doesn't fit Luigi, so he doesn't wear it.",
    "This outfit doesn't fit Peach, so she doesn't wear it. Left and right: the ones that do.",
    "This outfit doesn't fit Bowser, so he doesn't wear it. Left and right: the ones that do.",
};

static int makeRows(void) {
    const int pick = portPlayAs();
    const int brother = pick == PORT_PLAY_AS_MARIO && portBrothersOn();
    /* a character pack shown over the pick (docs/CHARACTER_PACKS.md): its name, how many of Mario's
     * animations it has of its own, and none of the pick's colours (they fit the pick's own model) */
    const int look = portPlayAsLook();
    const PortPick* own = portPick(look);
    const int colours = own != NULL ? own->colourRows : pick;
    static char sAnims[96];
    size_t i;
    int n = 0, k, changed;
    if (look == sRowsPick && brother == sRowsBrother && sRows > 0) {
        return 0;
    }
    kRows[n++] = (PortWardrobeRow){PORT_WARD_HEADING, 0, look != pick ? "Mario" : kPickNames[pick], NULL, PORT_WARD_SHOW_MARIO, 0, 0};
    if (look != pick) {
        snprintf(sAnims, sizeof(sAnims), "%s",
                 portTrf("%d of %d animations of its own", portCharPackAnimCount(portPlayAsPack()),
                         PORT_CHAR_PACK_MARIO_ANIMS));
        kRows[n++] = (PortWardrobeRow){PORT_WARD_SUBHEADING, 0, sAnims, NULL, PORT_WARD_SHOW_MARIO, 0, 0};
    }
    if (portCosmeticsLookCount() > 0 && look == pick) {
        kRows[n++] = (PortWardrobeRow){PORT_WARD_LOOKS, pick, "Looks", kLooksNotes[pick], PORT_WARD_SHOW_MARIO, 0, 0};
    }
    for (i = 0; i < sizeof(kPickParts) / sizeof(kPickParts[0]); i++) {
        if (portCosmeticsSlotPick(kPickParts[i].slot) == colours) {
            kRows[n++] = (PortWardrobeRow){PORT_WARD_SLOT, kPickParts[i].slot, kPickParts[i].label, NULL, PORT_WARD_SHOW_MARIO, 0, 0};
            if (kPickParts[i].slot == PORT_COSMETIC_PEACH_HAIR && look == pick) {
                kRows[n++] = (PortWardrobeRow){PORT_WARD_HAIRSTYLE, 0, "Hairstyle", NULL, PORT_WARD_SHOW_MARIO, 0, 0};
            }
        }
    }
    if (look == pick) { /* (whoever is played: not over a character pack, which has its own model) */
        kRows[n++] = (PortWardrobeRow){PORT_WARD_GOLD, 0, "Gold", NULL, PORT_WARD_SHOW_MARIO, 0, 0};
    }
    kRows[n++] = (PortWardrobeRow){PORT_WARD_COSTUME, 0, "Costume", NULL, PORT_WARD_SHOW_MARIO, 0, 0};
    if (brother) { /* player 2's Luigi (Brothers mode): his looks and colours, he on the stage */
        kRows[n++] = (PortWardrobeRow){PORT_WARD_HEADING, 0, "Luigi (player 2)", NULL, PORT_WARD_SHOW_BROTHER, 0, 0};
        kRows[n++] = (PortWardrobeRow){PORT_WARD_LOOKS, PORT_PLAY_AS_LUIGI, "Looks", kLooksNotes[PORT_PLAY_AS_LUIGI], PORT_WARD_SHOW_BROTHER, 0,
                           0};
        for (i = 0; i < sizeof(kPickParts) / sizeof(kPickParts[0]); i++) {
            if (portCosmeticsSlotPick(kPickParts[i].slot) == PORT_PLAY_AS_LUIGI) {
                kRows[n++] = (PortWardrobeRow){PORT_WARD_SLOT, kPickParts[i].slot, kPickParts[i].label, NULL, PORT_WARD_SHOW_BROTHER, 0, 0};
            }
        }
    }
    if (pick == PORT_PLAY_AS_MARIO && portPm64Linked() != PM64_NONE) {
        kRows[n++] = (PortWardrobeRow){PORT_WARD_PM64, 0, "Paper Mario 64 look",
                           "Mario as his Paper Mario sprite, from your linked ROM: in the field and in battle.",
                           PORT_WARD_SHOW_MARIO, 0, 0};
    }
    for (i = 0; i < (size_t)LOOK_ROWS && portLabOn("wardrobe_looks"); i++) { /* (a Lab: port/include/port/labs.h) */
        kRows[n++] = kLookRows[i];
    }
    for (i = 0; i < (size_t)REST; i++) {
        kRows[n++] = kRest[i];
    }
    if (pick != PORT_PLAY_AS_PEACH) {
        /* (Peach's hairstyle shows in her interludes too, whoever is played: her own row, she on the stage; last,
           so the rows above keep their places) */
        kRows[n++] = (PortWardrobeRow){PORT_WARD_HEADING, 0, "Peach", NULL, PORT_WARD_SHOW_PEACH, 0, 0};
        kRows[n++] = (PortWardrobeRow){PORT_WARD_HAIRSTYLE, 0, "Hairstyle", NULL, PORT_WARD_SHOW_PEACH, 0, 0};
    }
    /* (the rows this game has nothing behind: left out) */
    for (i = 0, k = 0; i < (size_t)n; i++) {
        if (portWardrobeRowFits(&kRows[i])) {
            kRows[k++] = kRows[i];
        }
    }
    changed = sRowsPick >= 0;
    sRows = k;
    sRowsPick = look;
    sRowsBrother = brother;
    return changed;
}

const PortWardrobeRow* portWardrobeRows(int* count, int* changed) {
    const int c = makeRows();
    if (changed != NULL) {
        *changed = c;
    }
    *count = sRows;
    return kRows;
}

int portWardrobeYoshiLocked(void) {
    return portReplayActive();
}

int portWardrobeHeading(const PortWardrobeRow* r) {
    return r->kind == PORT_WARD_HEADING || r->kind == PORT_WARD_SUBHEADING;
}

/* Playing together online, each character wears the colours of the player who plays it (docs/ONLINE_COLOURS.md):
   the other player (1-4) who plays row i's character on this screen, so that its colours here are theirs and
   this row's choice shows only when this player plays it; 0 when it is this player's own. A heading's is its
   first row's. */
int portWardrobeRowPlayer(int i) {
    const PortWardrobeRow* r;
    size_t k;
    if (i < 0 || i >= sRows) {
        return 0;
    }
    r = &kRows[i];
    if (portWardrobeHeading(r)) {
        return i + 1 < sRows && !portWardrobeHeading(&kRows[i + 1]) && kRows[i + 1].show == r->show &&
                       (r->show != PORT_WARD_SHOW_PARTNER || kRows[i + 1].party == r->party)
                   ? portWardrobeRowPlayer(i + 1)
                   : 0;
    }
    if (r->kind == PORT_WARD_SLOT) {
        return portCosmeticsSlotPlayer(r->slot);
    }
    if (r->kind == PORT_WARD_HAIRSTYLE) { /* (Peach's: her colours' player's, as her Hair row) */
        return portCosmeticsSlotPlayer(PORT_COSMETIC_PEACH_HAIR);
    }
    if (r->kind == PORT_WARD_LOOKS) { /* (a character's looks: its colours' player) */
        for (k = 0; k < sizeof(kPickParts) / sizeof(kPickParts[0]); k++) {
            if (portCosmeticsSlotPick(kPickParts[k].slot) == r->slot) {
                return portCosmeticsSlotPlayer(kPickParts[k].slot);
            }
        }
    }
    return 0;
}

/* that player's name in the game's encoding */
const char* portWardrobePlayerName(int player) {
    static char sName[SS_NAME * 2];
    portStateSyncPlayerNameShown(player, sName, sizeof(sName));
    if (sName[0] == 0) {
        snprintf(sName, sizeof(sName), "%s", portTrGame(player == 1 ? "The host" : "A player"));
    }
    return sName;
}

/* the row's note: its own, or its slot's, or how the colours go */
const char* portWardrobeRowNote(const PortWardrobeRow* r) {
    if (r->kind == PORT_WARD_YOSHI) {
        return portWardrobeYoshiLocked() ? kYoshiLocked : kYoshiNote;
    }
    if (r->kind == PORT_WARD_COSTUME) {
        const int c = portCostumeCurrent();
        if (c > 0 && !portCostumeFits(c - 1)) {
            return kCostumeNoFit[portPlayAs()];
        }
        if (c > 0 && !portCostumeUnlocked(c - 1)) {
            /* (the setting is the device's, the unlocks each file's: another file's costume isn't worn here) */
            return "This file hasn't unlocked this costume yet, so it isn't worn. Left and right: the ones it has.";
        }
        return "An enemy's outfit, cut from its own paper: one more each time an enemy joins the Tattle Log.";
    }
    if (r->kind == PORT_WARD_GOLD) {
        /* (the setting is the device's, the unlock each file's, as a costume's) */
        if (!portGoldLookUnlocked()) {
            return "Earned with every Tattle, badge and recipe.";
        }
        return portGoldLookChosen() ? "Gold paper, everywhere: the reward for a complete Journal."
                                    : "Your reward for a complete Journal: gold paper.";
    }
    if (r->kind == PORT_WARD_HAIRSTYLE) {
        return kHairNote;
    }
    if (r->kind == PORT_WARD_LOOK) {
        return portLooksCount() == 0 ? "No saved looks yet: Save this look keeps the one you wear now."
                                     : "Left and right: wear the next saved look at once.";
    }
    if ((r->kind == PORT_WARD_LOOK_OVER || r->kind == PORT_WARD_LOOK_RENAME || r->kind == PORT_WARD_LOOK_DELETE) && sLook < 0) {
        return "Choose a saved look above first.";
    }
    if (r->kind == PORT_WARD_SKIN) {
        /* (a partner's own character pack, from the mods folder, is theirs alone: char_pack.h) */
        return portSkinCountFor(r->party) == 0 ? "Put a character pack in the mods folder to dress them as someone else."
                                               : "Someone else in their place: your character packs.";
    }
    if (r->note != NULL) {
        return r->note;
    }
    if (r->kind == PORT_WARD_SLOT && portCosmeticsSlotNote(r->slot) != NULL) {
        return portCosmeticsSlotNote(r->slot);
    }
    return kStepNote;
}

/* the row's value in the game's encoding ("" for none) */
const char* portWardrobeRowValue(const PortWardrobeRow* r) {
    if (r->kind == PORT_WARD_LOOKS) {
        const int look = portCosmeticsLookOf(r->slot);
        return portTrGame(look >= 0 ? portCosmeticsLookNameOf(r->slot, look) : "Your own");
    }
    if (r->kind == PORT_WARD_THEME) {
        return portTrGame(portCosmeticsThemeName(portCosmeticsTheme()));
    }
    if (r->kind == PORT_WARD_SLOT) {
        /* (a part of the status bar or menus with no colour of its own: the theme's) */
        return portTrGame(portCosmeticsSlotThemed(r->slot) ? "Theme"
                                                           : portCosmeticsColourName(portCosmeticsChoice(r->slot)));
    }
    if (r->kind == PORT_WARD_YOSHI) {
        return portTrGame(kYoshiColours[portWardrobeYoshiColour()]);
    }
    if (r->kind == PORT_WARD_COSTUME) {
        const int c = portCostumeCurrent();
        return portTrGame(c > 0 ? portCostumeName(c - 1) : "None");
    }
    if (r->kind == PORT_WARD_PM64) {
        return portTrGame(portPm64MarioLookOn() ? "On" : "Off");
    }
    if (r->kind == PORT_WARD_HAIRSTYLE) {
        return portTrGame(portPeachPonytailOn() ? "Ponytail" : "Original");
    }
    if (r->kind == PORT_WARD_GOLD) {
        return portTrGame(!portGoldLookUnlocked() ? "Locked" : portGoldLookChosen() ? "On" : "Off");
    }
    if (r->kind == PORT_WARD_LOOK) {
        static char sLookText[PORT_LOOK_NAME + 8];
        if (sLook < 0 || sLook >= portLooksCount()) {
            return portTrGame(portLooksCount() == 0 ? "None yet" : "None chosen");
        }
        portTextForGame(portLooksName(sLook), sLookText, sizeof(sLookText));
        return sLookText;
    }
    if (r->kind == PORT_WARD_LOOK_SAVE) {
        static char sCountText[16];
        snprintf(sCountText, sizeof(sCountText), "%d/%d", portLooksCount(), PORT_LOOKS_MAX);
        return sCountText;
    }
    if (r->kind == PORT_WARD_SKIN) {
        static char sSkinText[64];
        const int k = portSkinOf(r->party);
        if (k < 0) {
            return portTrGame("Their own");
        }
        portTextForGame(portSkinName(k), sSkinText, sizeof(sSkinText)); /* (its mod's name: UTF-8) */
        return sSkinText;
    }
    if (r->kind == PORT_WARD_STICKER_KIND) {
        static const char* const kKinds[PORT_STICKER_KINDS] = {"Faces", "Items", "Enemies"};
        static char sKindText[64];
        const int k = portStickerKindChosen();
        snprintf(sKindText, sizeof(sKindText), "%s (%d)", portTrGame(kKinds[k]), portStickerUnlockedCount(k));
        return sKindText;
    }
    if (r->kind == PORT_WARD_STICKER) {
        const int c = portStickerChosen();
        return c >= 0 ? portStickerName(c) : portTrGame("None yet");
    }
    if (r->kind == PORT_WARD_STICK) {
        static char sHereText[48];
        snprintf(sHereText, sizeof(sHereText), portTrGame("%d here"), portStickersHere());
        return sHereText;
    }
    return "";
}

int portWardrobeRowStep(const PortWardrobeRow* r, int dir, const char** said) {
    if (r->kind == PORT_WARD_LOOKS) {
        /* (whose: the row's, the pick or player 2's Luigi) */
        const int n = portCosmeticsLookCountOf(r->slot);
        const int look = portCosmeticsLookOf(r->slot);
        /* from his own colours, the first look one way or the last the other */
        portCosmeticsSetLookOf(r->slot, look < 0 ? (dir > 0 ? 0 : n - 1) : (look + dir + n) % n);
        return 1;
    }
    if (r->kind == PORT_WARD_SLOT) {
        portCosmeticsStep(r->slot, dir);
        return 1;
    }
    if (r->kind == PORT_WARD_THEME) {
        portCosmeticsStepTheme(dir);
        return 1;
    }
    if (r->kind == PORT_WARD_YOSHI && !portWardrobeYoshiLocked()) {
        portWardrobeYoshiStep(dir);
        return 1;
    }
    if (r->kind == PORT_WARD_COSTUME) {
        portCostumeStep(dir);
        return 1;
    }
    if (r->kind == PORT_WARD_PM64) {
        portPm64MarioLookSet(!portPm64MarioLookOn());
        return 1;
    }
    if (r->kind == PORT_WARD_HAIRSTYLE) {
        /* (two styles: left, right and A all switch; her models in the field and on the stage follow at once) */
        portPeachPonytailSet(!portPeachPonytailOn());
        return 1;
    }
    if (r->kind == PORT_WARD_GOLD) {
        if (!portGoldLookUnlocked()) {
            return 0; /* (locked: the note says how it's earned) */
        }
        portGoldLookSet(!portGoldLookChosen());
        return 1;
    }
    if (r->kind == PORT_WARD_LOOK) {
        /* quick-switch: the next saved look, worn at once (the stage shows it); what couldn't be worn said */
        const int n = portLooksCount();
        if (n == 0) {
            return 0;
        }
        sLook = sLook < 0 || sLook >= n ? (dir > 0 ? 0 : n - 1) : (sLook + dir + n) % n;
        *said = portLooksWear(sLook);
        return 1;
    }
    if (r->kind == PORT_WARD_SKIN) {
        portSkinStep(r->party, dir);
        return portSkinCountFor(r->party) > 0;
    }
    if (r->kind == PORT_WARD_STICKER_KIND) {
        portStickerStepKind(dir);
        return 1;
    }
    if (r->kind == PORT_WARD_STICKER) {
        portStickerStep(dir);
        return 1;
    }
    return 0;
}

/* the saved looks' A (port/include/port/wardrobe_looks.h): what it did, or why not, in the help box */
static void lookRenamed(const char* name) {
    portLooksRename(sLook, name);
}

const char* portWardrobeLookAct(int row, int* done) {
    const int kind = row >= 0 && row < sRows ? kRows[row].kind : -1;
    const char* said = NULL;
    int ok = 1;
    if (kind == PORT_WARD_LOOK_SAVE) {
        const int i = portLooksSaveNew();
        ok = i >= 0;
        if (ok) {
            sLook = i;
            said = "Saved. Rename gives it a name of its own.";
        } else {
            said = "All 8 are kept: save over one or delete one first.";
        }
    } else if (sLook < 0 || sLook >= portLooksCount()) {
        ok = 0;
        said = "Choose a saved look above first.";
    } else if (kind == PORT_WARD_LOOK_RENAME) {
        portPauseTextOpen("Rename", portLooksName(sLook), PORT_LOOK_NAME - 1, PORT_PAUSE_CHARS_NAME, lookRenamed);
    } else if (sConfirm != row) {
        sConfirm = row; /* (Save over it, Delete: a second A does it) */
        said = kind == PORT_WARD_LOOK_OVER ? "Press {A} again to save over it." : "Press {A} again to delete it.";
    } else if (kind == PORT_WARD_LOOK_OVER) {
        portLooksSaveOver(sLook);
        sConfirm = -1;
        said = "Saved over.";
    } else {
        portLooksDelete(sLook);
        sLook = portLooksCount() > 0 ? (sLook < portLooksCount() ? sLook : portLooksCount() - 1) : -1;
        sConfirm = -1;
        said = "Deleted.";
    }
    *done = ok;
    return said;
}

/* the row's note for the help box, in the game's language: refusal (what the last press said) in its place */
void portWardrobeRowHelp(int i, const char* refusal, char* text, size_t size) {
    int player;
    if (i < 0 || i >= sRows) {
        text[0] = '\0';
        return;
    }
    if (sConfirm != i) {
        sConfirm = -1; /* (a question asked on another row: forgotten) */
    }
    snprintf(text, size, "%s", portTrGame(refusal != NULL ? refusal : portWardrobeRowNote(&kRows[i])));
    if (kRows[i].kind == PORT_WARD_COSTUME && refusal == NULL) {
        /* (how many this file has of them all) */
        const size_t len = strlen(text);
        char count[64];
        snprintf(count, sizeof(count), portTrGame("(%d of %d unlocked)"), portCostumeUnlockedCount(),
                 portCostumeCount());
        snprintf(text + len, size - len, " %s", count);
    }
    if (refusal == NULL && (player = portWardrobeRowPlayer(i)) > 0) {
        /* (another player plays this row's character: whose colours show, and that this choice is kept) */
        snprintf(text, size,
                 portTrGame(portCosmeticsOthersShown()
                                ? "%s plays this character: their colours show here. Yours are kept for when you do."
                                : "%s plays this character: the game's own colours show here (Show other players' "
                                  "colours is off). Yours are kept."),
                 portWardrobePlayerName(player));
    }
}

/* the page opened: nothing asked, and the look last worn or saved chosen */
void portWardrobeRowsOpened(void) {
    sConfirm = -1;
    if (sLook < 0 || sLook >= portLooksCount()) {
        sLook = portLooksLast();
    }
}

int portWardrobeLookChosen(void) {
    return sLook >= 0 && sLook < portLooksCount() ? sLook : -1;
}

const char* portWardrobePickName(int pick) {
    return kPickNames[pick >= 0 && pick < PORT_PLAY_AS_COUNT ? pick : 0];
}

const char* portWardrobeYoshiColourName(int colour) {
    return kYoshiColours[(colour % 7 + 7) % 7];
}

unsigned portWardrobeYoshiRgb(int colour) {
    return kYoshiRgb[(colour % 7 + 7) % 7];
}
