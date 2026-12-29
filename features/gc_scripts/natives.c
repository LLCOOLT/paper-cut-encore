/* The functions that the scripts of Paper Cut's own moves call: each only says which of this game's functions is meant (natives.inc). */
#include "evt/evt_cmd.h"
#include "battle/battle_sub.h"
#include "manager/evtmgr.h"

s32 gcNative(EventEntry* event, int native); /* events.c */

enum {
    NATIVE_NONE,
#define X(name) NATIVE_##name,
#include "natives.inc"
#undef X
};

#define X(name) \
    USER_FUNC(name); \
    USER_FUNC(name) { \
        (void)isFirstCall; \
        return gcNative(event, NATIVE_##name); \
    }
#include "natives.inc"
#undef X

/* What the badges that drain HP and FP give back at the end of a move. */
EVT_BEGIN(btldefaultevt_SuitoruBadgeEffect)
    CALL(gcSuitoruBadgeEffect)
    RETURN
EVT_END()

/* The card of a Tattle, of whom LW(3) and LW(4) name. The unit's number 0 tells how far it is: 1 lets it open, at 3 it is there, 4 lets it
 * close, at 6 it is gone. */
EVT_BEGIN(christine_dictionary_event)
    CALL(gcTattleCardOpen)
    LABEL(0)
    CALL(gcTattleCard, LW(3), LW(4))
    CALL(btlevtcmd_GetUnitWork, BTL_UNIT_SELF, 0, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 6)
        WAIT_FRAMES(1)
        GOTO(0)
    END_IF
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, 0, 0)
    RETURN
EVT_END()
