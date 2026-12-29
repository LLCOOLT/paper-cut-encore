#pragma once
// Which part of Paper Cut's models moves which bone of this game's, for each character that Play as shows.

#include "types.h"

namespace pce {
namespace play_as_anims {

/**
 * A part of the model the recipes were made on. It turns about its place at rest, which is the bone `at`'s, moved by `x` and
 * `y`; so the arms are as long as this game's, whatever the other game's were.
 */
struct Part {
    s16 number;    // in the recipes
    s8 parent;     // the place in the list, before this one; -1: none
    const char* at;
    f32 x, y;
    bool isShown;  // at rest
};

/** A bone that goes along with a part. The bones below it go with it by themselves. */
struct Follow {
    const char* bone;
    s8 part;  // the place in the list of parts
};

/** The drawing of a material while a recipe shows something. The last one that holds counts. */
struct Drawing {
    enum Kind : u8 {
        PICTURE,  // the picture slot `number` shows `value`
        SHOWN,    // the part `number` is shown
        SQUASHED, // the part `number` is squashed to less than `value` hundredths of its height
        TURNED,   // the part `number` is turned by `value` degrees or more to that side (negative: clockwise)
    };
    Kind kind;
    s16 number;
    s16 value;
    const char* material;
    const char* texture;
};

/** Where the hammer is held: a part of its own below the hand that holds it. */
struct Grip {
    s16 number;   // the part's in the recipes; also its picture slot's is `slot`
    s16 slot;
    s8 hand;      // the place of the hand in the list of parts
    const char* bone;  // the hand's, whose depth the hammer has
    f32 x, y;     // the middle of the fist, from the hand's place at rest
    f32 scale;    // the hammer's size
};

/**
 * A drawing on a net of points that the recipes move, instead of a part. What becomes of it as a whole, how it is turned,
 * stretched and leaning, is given to a part with a number of its own.
 */
struct Sheet {
    struct Point {
        s16 number;
        f32 x, y;  // at rest
    };
    s16 number;
    const Point* points;  // enough of them to tell
    int pointCount;
    f32 x, y;             // the part's place at rest, in the recipes' units
};

struct Rig {
    const char* pack;
    f32 unit;     // the recipes' units in one of this game's
    const Part* parts;
    int partCount;
    const Follow* follows;
    int followCount;
    const Drawing* drawings;
    int drawingCount;
    Grip grip;
    int numberCount;  // the parts and picture slots in the recipes
    int slotCount;
    const Sheet* sheets = nullptr;
    int sheetCount = 0;
    bool hides = false;  // a part that the recipes don't show is not seen
};

/** The rig for the character file `file` ("LUG", "PCH_Back" ..); `backRecipe`: for a recipe made for its back. */
const Rig* GetRig(const char* file, bool backRecipe);

/** What a character plays for the animation `clip` (without "N_") of Mario's. */
struct Choice {
    const char* own;     // an animation of its own, or null
    const char* recipe;  // or a recipe, or null
    enum How : u8 {
        PLAY,   // frame by frame as long as it goes, then its end stays
        FIT,    // as long as Mario's takes
        END,    // only its end
        BACK,   // from its end to its beginning, as long as Mario's takes
        BEGIN,  // only its beginning
        MIDDLE, // only the frame halfway
    } how;
    /** What the whole paper does in Mario's animation besides: he hangs on a rod, or turns over. The character does it too. */
    enum Carry : u8 {
        STANDS,
        CARRIED,  // moved and turned as he is
        TUCKED,   // the same for the recipes that are low by themselves
        HANGS,    // the same, and the hands are as high as his
    } carry;
};
/**
 * MAR_HammerR has the spin hammer's poses, by names that other animations have too: `clip` begins with this for them. Its origin
 * is in Mario's middle.
 */
inline constexpr char SPIN[] = "Spin";
inline constexpr f32 SPIN_HEIGHT = 2.1f;
/** False: nothing fits, Mario's own picture has to show. `file`: the character's front. */
bool Choose(const char* file, bool isBack, bool isBattle, const char* clip, Choice* out);
}  // namespace play_as_anims
}  // namespace pce
