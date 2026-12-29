#pragma once
// Mario alone: the partner can be sent to rest, so that nobody follows Mario on the field or stands beside him in battle, until a
// partner is chosen again (features/partner_wheel/alone.cpp).

#include "types.h"

/** The file's word: he goes without a partner though some are there, and a new room brings none back. */
bool pce_IsMarioAlone();
/** The menu or the wheel closes on the partner who is out: whether he was asked to rest. True once. */
bool pce_TakeRestWish();
bool pce_IsRestWished();
/** Sends the partner who is out to rest, with the goodbye of a change of partners. */
void pce_SendPartnerToRest();
/** One frame of the Start menu's wheel, which points at the partner `party`. `isChosen`: A. True: he goes to rest. */
bool pce_PartyTabRests(s32 party, bool isChosen);
/** The same of the wheel on L. True: it closes, and he goes to rest. */
bool pce_WheelRests(s32 party);
/**
 * A script asks for the partner, and there is none. If a scene needs one, the last one comes back at Mario's side. True: he isn't
 * ready yet, the script asks again. `isSpeaking`: a line of his is next.
 */
bool pce_SceneCallsPartner(bool isSpeaking);
