#pragma once
// The enemies by the numbers of Paper Cut's code (port/party.h).

namespace pce {
namespace paper_cut {

/** The game's name for the enemy, such as "KURIBOO"; null for a number that is no enemy of the Tattle Log. */
const char* GetEnemyKind(int unit);

}  // namespace paper_cut
}  // namespace pce
