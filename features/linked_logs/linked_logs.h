#pragma once
// What the Tattle Log of Paper Mario 64 holds (linked_logs.cpp).

namespace pce {
namespace linked_logs {

/** Of the enemies with a page: how many were met in a battle of the game, and how many there are. */
void CountFoes(int* met, int* all);
/** The card players offer duels in this game: their book has something to tell. */
bool HasCardPlayers();
/** Of the dishes: how many were cooked, and how many there are. */
void CountDishes(int* cooked, int* all);

}  // namespace linked_logs
}  // namespace pce
