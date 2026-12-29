#pragma once
// People of the game's rooms who offer a duel with tattle cards (features/tattle_cards).

namespace wld {
namespace fld {
namespace npc {
class Npc;
}  // namespace npc
}  // namespace fld
}  // namespace wld

/** A talk of Mario's with `npc` ended. */
void pce_TalkedTo(const wld::fld::npc::Npc* npc);
/** The same, for those who offer Paper Cut's modes after their talk (features/town_offers). */
void pce_TalkEnded(const wld::fld::npc::Npc* npc);
