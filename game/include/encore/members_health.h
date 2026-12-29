#pragma once
// The friends in the partners' places have HP and ranks of their own (features/paper_cut/linked_health.cpp).

#include "types.h"

/** The most HP, without badges, of whoever stands in the partner's place at that rank; `own` is the partner's. */
s32 pce_GetPartnerMaxHp(s32 party, s32 rank, s32 own);
/** The game fills the HP of every partner, or of one (`party`): those who are put away get theirs too. */
void pce_PartnersHealed(s32 party = 0);
/** ..gives `hp` to all of them.. */
void pce_PartnersGetHp(s32 hp);
/** ..and has those who fell get up with 1 HP. */
void pce_PartnersGetUp();
/** Somebody in Rogueport is about to raise a partner's rank: until he is done each partner stands in the own place. */
void pce_PartnersAreRanked();
