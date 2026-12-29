#pragma once
// Paper Mario 64's badges and food as items of this game (linked_items.cpp).
#include <string>

namespace linked {

/** Places in the list of the badges that do what none of this game's does (port/pm64_media.h). */
enum { BADGE_ATTACK_FX, BADGE_DIZZY_STOMP = 5, BADGE_PEEKABOO = 12, BADGE_PAY_OFF, BADGE_SPEEDY_SPIN, BADGE_SPIN_ATTACK, BADGE_DIZZY_ATTACK };

/** The id in this game of Paper Mario 64's badge or food with this place in Paper Cut's lists (port/pm64_media.h). */
std::string GetBadgeId(int badge);
std::string GetFoodId(int food);
/** How many of the badge Mario wears, 0 while the badges are switched off or their game isn't linked. */
int CountWornBadge(int badge);

}  // namespace linked
