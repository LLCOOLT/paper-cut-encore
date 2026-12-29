#pragma once
// Sets of options that are chosen together: an option whose values are the names of sets.

#include <vector>

#include "types.h"

namespace pce {
namespace adventure {

struct SetValue {
    const char* key;  // an option, "FOLDER.NAME"; one that isn't installed is passed over
    s32 value;
};

/** The sets behind the choice `key`: the values of its places, in order. The last place is "custom" and has none. */
class OptionSets {
public:
    OptionSets(const char* key, std::vector<std::vector<SetValue>> sets) : m_Key(key), m_Sets(std::move(sets)) {}

    /** Every frame: applies a set the player has just chosen, or has the choice say which set the options are now. */
    void update();

private:
    bool isSet(size_t set) const;

    const char* m_Key;
    std::vector<std::vector<SetValue>> m_Sets;
    s32 m_Last = -1;  // the choice in the frame before
};

}  // namespace adventure
}  // namespace pce
