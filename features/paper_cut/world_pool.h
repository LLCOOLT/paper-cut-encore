#pragma once
// The randomizer's more finds as things of this game (world_pool.cpp).

#include <string>

namespace pce {
namespace paper_cut {

/** Puts the partners of the linked games and of Luigi into the game's table of items, which was just loaded. */
void AddPoolItems();
/** This game's name for one of the finds by Paper Cut's number (port/battlex.h), "" when it isn't one or isn't here. */
std::string FindPoolItem(int number);
/** What it is called for the player, as UTF-8. */
std::string GetPoolItemName(const std::string& id);
/** Mario takes `id`: true when it was one of those partners, who has joined now. */
bool TakePoolItem(const char* id);

}  // namespace paper_cut
}  // namespace pce

/** A friend of a linked game or of Luigi's (linked_members.h) waits to be found, or was found and needs no partner's place. */
bool pce_IsFriendLocked(int member);
bool pce_IsFriendFound(int member);
