/* Parakarry's battle moves (scripts.inc includes this): the hit of Air Lift; what he does is in the file below. */

/* parakarryGrab(unit): before Air Lift's hit on the unit, its turn as it is (Gale Force's reaction turns it) and
 * no damage code yet (parakarryCarried reads the one the hit leaves) */
PORT_STATE_DATA static Vec sParakarryHeldRot;
static USER_FUNC(parakarryGrab) {
    BattleUnit* unit = evtUnit(event, event->args[0]);
    if (unit != NULL) {
        sParakarryHeldRot = unit->rotation;
        unit->damageCode = 0;
    }
    return EVT_RETURN_DONE;
}

/* parakarryCarried(unit, out): out := 1 when Air Lift's hit blew the unit away (TTYD's Gale Force landed). Then
 * TTYD's blow-away reaction (subsetevt_blow_dead: it spins and drifts off by itself) is stopped, the unit turned back,
 * and Parakarry carries it off himself. Not a unit with a blow-away event of its own (data 58): that one also settles
 * what hangs on the unit, at its end (Cortez's weapon struck off his list, which his last fall reads: a crash; a split
 * Magikoopa's clones gone with it), and banks its coins and Star Points. It's left to run: out 0, he lets go and the
 * unit drifts off by itself, as at Gale Force. */
static USER_FUNC(parakarryCarried) {
    BattleUnit* unit = evtUnit(event, event->args[0]);
    int held = 0;
    if (unit != NULL && (unit->damageCode & DAMAGE_HIT_MASK) == DAMAGE_HIT_GALE_FORCE && BtlUnit_CheckData(unit, 58)) {
        printf("[pm64] Air Lift: unit kind %d is blown away by its own event\n", (int)unit->currentKind);
        fflush(stdout);
    } else if (unit != NULL && (unit->damageCode & DAMAGE_HIT_MASK) == DAMAGE_HIT_GALE_FORCE) {
        if (unit->damageEventId != 0) {
            evtDeleteID(unit->damageEventId);
            unit->damageEventId = 0;
        }
        unit->rotation = sParakarryHeldRot;
        held = 1;
    }
    evtSetValue(event, event->args[1], held);
    return EVT_RETURN_DONE;
}

#include "parakarry_moves.inc" /* his four scripts */
