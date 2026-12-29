#pragma once
// Paper Cut's own motions for Play as (extern/paper_cut/assets/luigi/*_anims.bin): key data over the named parts of a character,
// in the form tools/port/luigi_pack.py writes in Paper Cut's repository. Here they are read, and evaluated at a frame.

#include <map>
#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace play_as_anims {

/** How far a part is from where it is at rest. */
struct Change {
    f32 x, y, z;    // in the recipe's units
    f32 sx, sy;     // 1: as at rest
    f32 turn;       // in degrees, counter-clockwise seen from the front
};

/** All parts, pictures and visibilities of a recipe at a frame. */
struct Moment {
    std::vector<Change> parts;   // by the part's number
    std::vector<s32> pictures;   // by the picture slot: which of its drawings
    std::vector<s32> shown;      // by the part's number: what the recipe adds to its visibility at rest
    std::vector<f32> points;     // how far the points of the drawings have moved, across and up; only if the recipe moves any
};

/** One motion. Its times are frames, 60 a second. */
class Recipe {
public:
    Recipe(const u8* data, u32 size);
    bool isValid() const { return m_IsValid; }
    bool loops() const { return m_Loops; }
    s32 getLength() const { return m_Length; }
    void evaluate(f32 frame, Moment* out) const;

private:
    struct Value {
        u16 index;  // 24 to a part
        f32 change;
        f32 slopeBegin, slopeEnd;
        bool isStep;
    };
    struct Step {
        u16 index;
        s16 change;
    };
    struct Shift {
        u16 point;
        f32 x, y;
    };
    struct Key {
        f32 time;
        std::vector<Value> values;
        std::vector<Step> pictures;
        std::vector<Step> shown;
        std::vector<Shift> shifts;
    };
    std::vector<Key> m_Keys;
    f32 m_Start;
    s32 m_Length;
    bool m_Loops;
    bool m_IsValid;
};

/**
 * The recipes of a character: "luigi", "peach", "peach_r", "bowser" or "bowser_r"; or of a partner of Luigi's, by the model they
 * were made on ("c_lp_bom").
 */
class Pack {
public:
    Pack(const u8* data, u32 size);
    const Recipe* find(const std::string& name) const;
    const std::map<std::string, Recipe>& getAll() const { return m_Recipes; }

private:
    std::map<std::string, Recipe> m_Recipes;
};
const Pack& GetPack(const char* name);

}  // namespace play_as_anims
}  // namespace pce
