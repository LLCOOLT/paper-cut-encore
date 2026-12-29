#pragma once
// The rank and the HP of a friend who stands in the place of one of Mario's partners (linked_members.h). They are his own: the
// partner whose place he takes keeps hers meanwhile.
#include <string>

namespace linked {

/** 0 to 2, as this game counts a partner's rank. `member`: a friend's number, or a partner's (pouch::PARTY_*). */
int GetRank(int member);
/** Gives him the rank, and the full HP of it. */
void SetRank(int member, int rank);
void GetHp(int member, int* hp, int* maxHp);
/** The most HP without badges. */
int GetMaxHp(int member, int rank);
/** "Super rank after chapter 4", for one of Luigi's partners whose rank still grows with the story; else empty. */
std::string GetNextRank(int member);

}  // namespace linked
