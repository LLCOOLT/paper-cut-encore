#pragma once
// The duel on the battle stage (stage.cpp).

#include "mode_kit/party_pads.h"

namespace pce {
namespace cards {

/** Everybody's controllers in a duel, also in one over the table. */
modes::PartyPads& GetPads();

/** Goes to the stage of the duel that portDuelBegin has made; false: that isn't possible. IsOnStage() ends with it. */
bool GoToStage();
bool IsOnStage();
/** The way there and back is over, however it went. */
void LeaveStage();

}  // namespace cards
}  // namespace pce
