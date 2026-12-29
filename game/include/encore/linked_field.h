#pragma once
// What the friends from the player's other games do on the field in the place of one of Mario's partners
// (features/paper_cut/linked_field.cpp).

#include "types.h"
#include "wld/chr/chr.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

enum pce_Hazard { PCE_HAZARD_WATER, PCE_HAZARD_LAVA, PCE_HAZARD_THORNS };

/** X: whether the friend in the place of `party` does something of his own. False: the partner's own ability begins. */
bool pce_LinkedActs(wld::fld::party::Party* party);
/** Mario is carried over it, and it does him nothing. */
bool pce_IsCarriedOver(pce_Hazard hazard);
/** `mask`, the faces that Mario goes through: while he is carried over water its surface isn't one of them. */
u64 pce_CarriedMask(u64 mask);
/** He sits on somebody. The partner's own steps are of no account meanwhile. */
bool pce_IsCarried();
/** How much higher than he stands he is drawn. */
f32 pce_GetCarriedHeight();
f32 pce_GetFriendSpeed();
/** The same for his speed in the air: Dashell's dash jump. */
f32 pce_GetFriendJumpSpeed();
/** What Mario is by a Pixl's doing, and which Pixl he rides on or runs with (0: none). */
bool pce_IsThin();
bool pce_IsSmall();
int pce_GetRide();
/** No foe sees him, or can touch him. */
bool pce_IsUnseen();
bool pce_IsUntouched();
/** How far round Mario the room is flipped (features/paper_cut/linked_flip.cpp), in degrees: the stick and the paper go by it. */
f32 pce_GetFlipTurn();
/** A flight on Yoshi: how long it lasts, and whether the button that keeps it up is still held. */
f32 pce_GetFlightTime(f32 own);
bool pce_HoldsFlight(bool isHeld);
/** How `thing` was touched in this frame. */
u32 pce_LinkedTouchesThing(wld::fld::mobj::Mobj* thing, u32 flags);
u32 pce_LinkedTouchesFoe(wld::fld::npc::Npc* npc, u32 flags);
bool pce_HasLinkedTouched(const wld::chr::Chr* chr);
/** Whether a Pixl has just struck this foe: its reaction script asks for the shell's touch, and the battle begins as after that. */
bool pce_HasLinkedStruck(const wld::chr::Chr* chr);
