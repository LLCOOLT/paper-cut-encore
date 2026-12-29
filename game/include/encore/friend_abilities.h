#pragma once
// What Luigi's partners do on the field in the place of one of Mario's, where it isn't what that one does
// (features/paper_cut/friend_abilities.cpp).

#include "as/handle.h"
#include "types.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/chr/chr.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"

/** X: whether the one who stands in the place of `party` does something of his own. False: the partner's own ability begins. */
bool pce_FriendActs(wld::fld::party::Party* party);
/** The places at which `npc` is touched, `flags` by the game: what a friend has thrown or done to him comes to that. */
u32 pce_FriendTouches(wld::fld::npc::Npc* npc, u32 flags);
/** `npc` was touched so in this frame. */
bool pce_HasFriendTouched(const wld::chr::Chr* npc);
/** The attack that a friend opens the battle with, already running; empty: the partner's own. `kind`: FIRSTATTACK_*. */
as::ContextHandle pce_StartFriendStrike(wld::btl::unit::BTLUNIT* unit, s32 kind);
