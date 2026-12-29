/* What the Pixls' battle moves (extern/paper_cut/src/common/pixl_*_pc.c) ask of the game around them, in battle. */
#include "gc.h"
#include "pixl_host.h"
#include "pm64_host.h"
#include "team_host.h"

#include "battle/battle.h"
#include "battle/battle_monosiri.h"
#include "battle/battle_unit.h"
#include "driver/msgdrv.h"
#include "manager/evtmgr.h"
#include "port/ac_cue.h"
#include "port/pixl.h"
#include "port/postgame_extra.h"
#include "port/spm.h"
#include "port/spm_sound.h"
#include "port/tr.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void pixlBattleInit(void);

int pixlInBattle(void) {
    int host, which = 0;
    for (host = 1; host <= 7 && which == 0; host++) {
        which = pixlHostIsOut(host) ? portSpmPixlInBattle(host) : 0;
    }
    return which;
}
int portSpmPixlInBattle(int host) {
    return portSpmPixlOnHost(host);
}
/* What pixl_core_pc.c does at the game's start: each Pixl's weapons and texts. */
void pixlHostInit(void) {
    int i;
    for (i = 1; i <= PORT_SPM_PIXLS; i++) {
        const PixlDef* const def = pixlDef(i);
        if (def != NULL && def->init != NULL) {
            def->init();
        }
    }
    pixlBattleInit();
}
int pixlRank(int which) {
    return pixlHostRank(portSpmPixlHost(which));
}

void pixlLog(int which, const char* format, ...) {
    char line[256];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    printf("[pixl] %s: %s\n", which > 0 && which <= PORT_SPM_PIXLS ? gPortPixlHosts[which - 1].name : "-", line);
    fflush(stdout);
}
/* The help lines name the GameCube's buttons by a lone letter: the marks for this game's own pictures of them. */
static const char* markButtons(const char* text) {
    static char sOut[512];
    size_t n = 0;
    const char* p;
    for (p = text; *p != '\0' && n + 6 < sizeof(sOut); p++) {
        const int isAlone = p > text && (p[-1] == ' ' || p[-1] == '\n') && (p[1] == ' ' || p[1] == '\n' || p[1] == ',' || p[1] == '!');
        if (isAlone && *p == 'A') {
            n += (size_t)sprintf(sOut + n, "{A}");
        } else if (isAlone && *p == 'R') {
            n += (size_t)sprintf(sOut + n, "{ZR}");
        } else {
            sOut[n++] = *p;
        }
    }
    sOut[n] = '\0';
    return sOut;
}
void pixlMsg(const char* tag, const char* english) {
    const char* const text = strncmp(tag, "pixl_ac_", 8) == 0 ? markButtons(portTrMessage(english)) : portTrMessage(english);
    const size_t length = strlen(tag);
    /* (the move's own text lies in this game's box of two lines, which would press one long line together) */
    pixlHostSetText(tag, length > 5 && strcmp(tag + length - 5, "_desc") == 0 ? portGameLayout(text, 38, 0) : text);
}

/* ---- sounds: Super Paper Mario's own where its disc has them, else this game's for the same thing */

int pixlSfx(const char* label, const char* other) {
    const int handle = label != NULL && label[0] != '\0' ? portSpmSfxPlay(label, 127, 64, 1.0f) : 0;
    if (handle <= 0 && other != NULL && other[0] != '\0') {
        pixlHostPlaySound(other);
    }
    return handle;
}
int pixlSfxAt(const char* label, const char* other, const float place[3]) {
    (void)place;
    return pixlSfx(label, other);
}
void pixlSfxStop(int handle) {
    if (handle > 0) {
        portSpmSfxStop(handle);
    }
}

/* ---- the timed presses of the GameCube game, which pixlBtlAcPress (gc_scripts.as) takes the place of */

s32 battleAcResult_TimingA(BattleWork* work) {
    (void)work;
    return 0;
}
s32 battleAcTimingA_GetSuccessFrame(BattleWork* work) {
    (void)work;
    return 0;
}
void portAcCueTimedPress(void* unit, int frames, int window, int isRing) {
    (void)unit, (void)frames, (void)window, (void)isRing;
}
void portAcFramesMark(BattleWork* work, const char* what) {
    (void)work, (void)what;
}

/* ---- the Tattle */

static const struct {
    const char* name; /* UNITKIND_ENEMY_* */
    BattleUnitType kind;
} FOES[] = {
    {"KURIBOO", UNIT_GOOMBA},           {"PATAKURI", UNIT_PARAGOOMBA},       {"TOGEKURI", UNIT_SPIKY_GOOMBA},
    {"KURIBOO_FIGHTER", UNIT_GOOMBA_GLITZVILLE}, {"YAMI_KURIBOO", UNIT_GLOOMBA}, {"NOKONOKO", UNIT_KOOPA_TROOPA},
    {"TOGENOKO", UNIT_KOOPATROL},       {"PATAPATA", UNIT_PARATROOPA},       {"MET", UNIT_BUZZY_BEETLE},
    {"PATAMET", UNIT_PARABUZZY},        {"TOGEZO", UNIT_SPINY},              {"HONENOKO", UNIT_DRY_BONES},
    {"BOOMERANG_BROS", UNIT_BOOMERANG_BRO}, {"FIRE_BROS", UNIT_FIRE_BRO},    {"KAMEC", UNIT_MAGIKOOPA},
    {"POISON_PAKKUN", UNIT_PUTRID_PIRANHA}, {"ICE_PAKKUN", UNIT_FROST_PIRANHA}, {"PANSY", UNIT_CRAZEE_DAYZEE},
    {"TWINKLING_PANSY", UNIT_AMAZY_DAYZEE}, {"CHOROBON", UNIT_FUZZY},        {"SAMBO", UNIT_POKEY},
    {"SAMBO_MUMMY", UNIT_POISON_POKEY}, {"BASABASA", UNIT_SWOOPER},          {"MOKUMOKU", UNIT_RUFF_PUFF},
    {"YAMI_TERESA", UNIT_DARK_BOO},     {"BUBBLE", UNIT_LAVA_BUBBLE},        {"BURST_WANWAN", UNIT_RED_CHOMP},
    {"KILLER", UNIT_BULLET_BILL},       {"KILLER_CANNON", UNIT_BILL_BLASTER},
};
#define OTHER_FOE 0x400 /* a foe that isn't in the list: this and the unit's number */

int gcHostGetFoeKind(int index) {
    const char* const name = pixlHostGetKindName(index);
    size_t i;
    for (i = 0; name != NULL && i < sizeof(FOES) / sizeof(FOES[0]); i++) {
        if (strncmp(name, "UNITKIND_ENEMY_", 15) == 0 && strcmp(name + 15, FOES[i].name) == 0) {
            return FOES[i].kind;
        }
    }
    return OTHER_FOE + index;
}
static int findUnit(int kind) {
    int i;
    for (i = 0; _battleWorkPointer != NULL && i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* const unit = _battleWorkPointer->units[i];
        if (unit != NULL && (int)unit->currentKind == kind) {
            return i;
        }
    }
    return -1;
}
TattleEntry* battleGetUnitMonosiriPtr(s32 kind) {
    static TattleEntry sEntry;
    const int unit = findUnit(kind);
    if (unit < 0) {
        return NULL;
    }
    pixlHostGetTattle(unit, &sEntry.enemyTag, &sEntry.tattleBtlTag);
    return &sEntry;
}
void battleSetUnitMonosiriFlag(BattleUnitType kind) {
    const int unit = findUnit((int)kind);
    if (unit >= 0) {
        pixlHostSetTattled(unit);
    }
}

void gcMoveCut(int unit) {
    gcUnitsRead();
    pixlBtlMoveCut(BattleGetUnitPtr(_battleWorkPointer, unit));
    pm64MoveCut(unit);
    teamMoveCut(unit);
    gcUnitsWriteBack();
}
int gcFoeActs(int unit) {
    int isStopped, script;
    gcUnitsRead();
    isStopped = pixlBtlEnemyAttack(unit);
    gcUnitsWriteBack();
    script = gcRunNew();
    if (script != 0) {
        teamHostWaitFor(gcEventGetUnit(script), script); /* the battle goes on when he is done */
    }
    return isStopped;
}
int portMsgHas(const char* tag) {
    return tag != NULL && msgSearch(tag)[0] != '\0';
}
