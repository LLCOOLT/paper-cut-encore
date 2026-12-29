#pragma once
// The colours of the Wardrobe. wardrobe.cpp knows the parts of the characters and changes their colours in a picture;
// live.cpp keeps the pictures that the game has loaded and changes them when an option does.

#include <memory>
#include <vector>

#include "types.h"

namespace pce {
namespace png {
struct Picture;
}
namespace faces {
struct Set;
}
namespace wardrobe {

struct Hsl {
    float hue, saturation, lightness;  // hue in degrees
    bool operator==(const Hsl& other) const {
        return hue == other.hue && saturation == other.saturation && lightness == other.lightness;
    }
};

/** What can have a colour of its own. */
enum PartId {
    PART_CAP,
    PART_OVERALLS,
    PART_HAIR,
    PART_HELMET,
    PART_KOOPS_SHELL,
    PART_KOOPS_HOODIE,
    PART_FLURRIE_HAIR,
    PART_FLURRIE_DRESS,
    PART_BOBBERY_BODY,
    PART_BOBBERY_FUSE,
    PART_VIVIAN_BODY,
    PART_VIVIAN_HAT,
    PART_VIVIAN_HAIR,
    PART_MOWZ_MASK,
    PART_MOWZ_CAPE,
    PART_FLURRIE_GOLD,
    PART_FLURRIE_EARRING,
    PART_HP,
    PART_FP,
    PART_STAR_POWER,
    PART_MENU,
    PART_LUIGI_CAP,
    PART_LUIGI_OVERALLS,
    PART_PEACH_DRESS,
    PART_PEACH_CROWN,
    PART_PEACH_HAIR,
    PART_PEACH_GLOVES,
    PART_PEACH_EARRINGS,
    PART_PEACH_SHOES,
    PART_BOWSER_SHELL,
    PART_BOWSER_HAIR,
    PART_BOWSER_SKIN,
    PART_BOWSER_SPIKES,
    PART_BOWSER_BRACELETS,
    PART_COUNT
};

/** Which parts have a new colour, and what. */
struct Colours {
    bool isOn[PART_COUNT];
    Hsl to[PART_COUNT];
};

/** What the line round a character is to be. */
struct LineColour {
    enum Kind { ORIGINAL, OF_PARTS, ONE } kind;  // OF_PARTS: a darker shade of the new colour beside it
    Hsl to;
    bool operator==(const LineColour& other) const;
};

/** Whose colours a texture file has: a character's, the status bar's or the menu's. */
struct Look;

struct Skin;

/** The colours a look has now, its skin, and the faces of the one played in Mario's place. The value {}: the game's own. */
struct Style {
    bool isAnyOn;  // one of its parts has a new colour
    Colours colours;
    LineColour line;
    bool isGold;  // all of it, over its colours
    std::shared_ptr<const Skin> skin;
    std::shared_ptr<const faces::Set> faces;
    bool operator==(const Style& other) const;
};

/** A compressed picture with its smaller sizes, as it lies in the memory. */
struct Image {
    const char* file;  // the name of its texture file
    const char* name;
    u32 format;  // the upper byte of an nn::gfx::ImageFormat
    s32 width, height;
    s32 pieces;  // pieces of 8 rows that lie on top of each other before the next beside them
    size_t size;  // of all sizes together
    std::vector<u8*> levels;
};

/** The look of a texture file, or null: nothing in it can change. */
const Look* FindLook(const char* fileName);
/** Notes what the player has chosen in Paper Cut's Wardrobe. On the game's own thread. */
void TakeColours();
/** What was noted, for a look. Any thread may ask. */
Style GetStyle(const Look& look);
/** The character's name in skins: "mario", "koops" and so on; null for the status bar and the menu. */
const char* GetWho(const Look& look);
/** Whether anything of a picture may change. */
bool CanChange(const Look& look, const Style& style, const Image& image);
/** Changes the picture, which has to be the game's own. Any thread may do it. */
void Change(const Look& look, const Style& style, const Image& image);

/** Changes an unpacked picture of the file `file` in the same way. Any thread may do it. */
void ChangePicture(const char* file, const Style& style, const char* name, png::Picture* picture);

/** Unpacks a picture in its full size. False: it is of a kind that no skin can change. */
bool ReadPicture(const Image& image, png::Picture* picture);

}  // namespace wardrobe
}  // namespace pce
