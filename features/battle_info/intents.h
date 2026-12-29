#pragma once
#include <map>

#include "types.h"

namespace battle_info {

/** Over the units their numbers in the turn order (by their ids), and over each enemy, if asked, what it will do in its next turn. */
void ShowIntents(const std::map<s32, s32>& places, bool hasIntents);

}  // namespace battle_info
