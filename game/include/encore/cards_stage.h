#pragma once
// Tattle card duels on the battle stage (features/tattle_cards/stage.cpp).

namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
}
}  // namespace btl
}  // namespace wld

/** The group of the battle whose stage a duel is played on; null: `id` is another battle. */
const wld::btl::data::BattleGroupData* pce_FindCardsGroup(const char* id);

/** The cards play in this battle: no unit has a turn, and nobody has lost. */
bool pce_CardsHoldBattle();
