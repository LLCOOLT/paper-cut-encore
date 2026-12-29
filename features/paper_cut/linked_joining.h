#pragma once
// When the Pixls join (linked_joining.cpp).
namespace linked {

/** Each has to be freed from a boss first. */
bool IsPixlByBoss();
/** That boss is beaten. */
bool IsPixlFree(int pixl);
/** The friends who join once this fight is won, two at most (port/members.h). How many. */
int GetHeld(int fight, int members[2]);

}  // namespace linked
