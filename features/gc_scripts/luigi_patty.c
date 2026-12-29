/* Patty's battle moves, as Paper Cut has them. He is on the GameCube disc alone: his figure and his motions come from there
 * (features/paper_cut/linked_paper_look.cpp), so the poses that his scripts name are played as they are. */
#include "luigi_host.h"
#include <math.h>
#include "port/ko_at0.h"
#define SLOT 4

static void say(const char* fmt, ...) { (void)fmt; }
static int rank(void) { return pm64HostRank(SLOT); }

/* A ring flung off his stack: from his place to the foe's on an arc, spinning flat. */
static struct {
    float from[3], to[3];
    int frame, frames, colour;
} sRing;
static USER_FUNC(patty_rings_hide) {
    (void)event, (void)isFirstCall;
    return EVT_RETURN_DONE; /* (the figure is drawn without them for as long as they are away) */
}
static USER_FUNC(patty_ring_fly) {
    float at[3], t;
    int k;
    if (isFirstCall) {
        for (k = 0; k < 3; k++) {
            sRing.from[k] = (float)evtGetValue(event, event->args[2 + k]);
            sRing.to[k] = (float)evtGetValue(event, event->args[5 + k]);
        }
        sRing.colour = evtGetValue(event, event->args[0]);
        sRing.frames = evtGetValue(event, event->args[8]) > 0 ? evtGetValue(event, event->args[8]) : 1;
        sRing.frame = 0;
    }
    t = (float)++sRing.frame / (float)sRing.frames;
    for (k = 0; k < 3; k++) {
        at[k] = sRing.from[k] + (sRing.to[k] - sRing.from[k]) * t;
    }
    at[1] += 26.0f * sinf(3.14159265f * t) - 20.0f * t + 14.0f;
    luigiHostRing(sRing.colour, at);
    if (sRing.frame < sRing.frames) {
        return EVT_RETURN_BLOCK;
    }
    luigiHostRing(-1, at);
    return EVT_RETURN_DONE;
}
static USER_FUNC(patty_ring_done) {
    (void)event, (void)isFirstCall;
    luigiHostRing(-2, NULL);
    return EVT_RETURN_DONE;
}

#define MODEL "c_lp_hannya"
#define LUIGI_HOST_POWER(weapon, power) ((weapon)->hpDamageWork[0] = (power))
#define BtlUnit_SetAnim(part, name) ((void)(part), luigiHostPose(name))
#include "../../extern/paper_cut/src/common/luigi_moves/patty.inc"

#include "../../extern/paper_cut/src/common/luigi_moves/patty_text.inc"

static void make(void) {
    pattyUnit();
    /* (this game knows two ways to reckon: by the rank and the press, or the first number alone) */
    sHop.hpDamageFn = sToss.hpDamageFn = sBun.hpDamageFn = sFirst.hpDamageFn = weaponGetPowerFromPartyAttackLv;
    sFirst.hpDamageWork[0] = sFirst.hpDamageWork[1] = 1;
    sFirst.hpDamageWork[2] = sFirst.hpDamageWork[3] = sFirst.hpDamageWork[4] = sFirst.hpDamageWork[5] = 2;
}
const LuigiMoves gLuigiPatty = {sWaza, kText, kMenuRanks, make, kBattlePoses, sizeof(kBattlePoses) / sizeof(kBattlePoses[0]), &sFirst};
