/* Paper Mario 64's badges (core/include/port/pm64_media.h): what each is, which of the game's badges it counts as, its
 * words and what its move costs. What a worn one does, how it is sold and drawn is each game's own (the GameCube game's:
 * port/src/common/pm64_badges_pc.c). */
#include "port/battlex.h"
#include "port/gc_numbers.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/pm64_text.h"
#include "port/settings.h"
#include "port/statesync.h"
#include <stdio.h>

static const Pm64Badge kBadges[] = {
    {"Attack FX A", NULL, 0x18A80, {GC_ITEM_ATTACK_FX_R}, GC_ITEM_ATTACK_FX_R},
    {"Attack FX B", NULL, 0x21A80, {GC_ITEM_ATTACK_FX_G}, GC_ITEM_ATTACK_FX_G},
    {"Attack FX C", NULL, 0x21F00, {GC_ITEM_ATTACK_FX_B}, GC_ITEM_ATTACK_FX_B},
    {"Attack FX D", NULL, 0x21840, {GC_ITEM_ATTACK_FX_Y}, GC_ITEM_ATTACK_FX_Y},
    {"Attack FX E", NULL, 0x21CC0, {GC_ITEM_ATTACK_FX_P}, GC_ITEM_ATTACK_FX_P},
    {"Dizzy Stomp",
     "Wear this to use Dizzy Stomp, a jump that can leave an enemy dizzy. It costs 2 FP.",
     0x17F40, {GC_ITEM_SLEEPY_STOMP}, GC_ITEM_SLEEPY_STOMP, 2},
    {"Mega Jump",
     "Wear this to use Mega Jump, a mighty stomp. It costs 6 FP.",
     0x1BE40, {GC_ITEM_POWER_JUMP, GC_ITEM_POWER_JUMP}, GC_ITEM_POWER_JUMP, 6},
    {"Mega Smash",
     "Wear this to use Mega Smash, a mighty hammer blow. It costs 6 FP.",
     0x1C500, {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_SMASH}, GC_ITEM_POWER_SMASH, 6},
    {"Power Quake",
     "Wear this to use Power Quake and shake every enemy on the ground or ceiling. It costs 4 FP.",
     0x16440, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_QUAKE_HAMMER}, GC_ITEM_QUAKE_HAMMER, 4},
    {"Mega Quake",
     "Wear this to use Mega Quake and rock every enemy on the ground or ceiling. It costs 7 FP.",
     0x16680, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_QUAKE_HAMMER, GC_ITEM_QUAKE_HAMMER}, GC_ITEM_QUAKE_HAMMER, 7},
    {"Triple Dip",
     "Lets you use three items in one turn. It costs 6 FP.",
     0x1B540, {GC_ITEM_DOUBLE_DIP, GC_ITEM_DOUBLE_DIP}, GC_ITEM_DOUBLE_DIP, 6},
    {"Damage Dodge",
     "A well-timed guard takes 1 more off the damage.",
     0x1F680, {GC_ITEM_DEFEND_PLUS}, GC_ITEM_DEFEND_PLUS},
    {"Peekaboo",
     "Shows every enemy's HP in battle.",
     0x213C0, {0}, GC_ITEM_TIMING_TUTOR},
    {"Pay-Off",
     "Pays you coins after a battle for the damage you took.",
     0x19EC0, {0}, GC_ITEM_REFUND},
    /* 0.5.1: the Spin Dash's (their effects: pm64_spin_pc.c); Dizzy Attack, the 17th, is past the first range */
    {"Speedy Spin",
     "Mario's Spin Dash goes farther.",
     0x1D940, {0}, GC_ITEM_SLOW_GO},
    {"Spin Attack",
     "Mario's Spin Dash defeats weaker enemies on the spot.",
     0x1DB80, {0}, GC_ITEM_BUMP_ATTACK},
    {"Dizzy Attack",
     "Mario's Spin Dash makes an enemy dizzy before the battle.",
     0x1D700, {0}, GC_ITEM_HEAD_RATTLE},
};
#define ATTACK_FX PORT_PM64_ATTACK_FX /* kBadges' first five */
#define BADGES (int)(sizeof(kBadges) / sizeof(kBadges[0]))
_Static_assert(BADGES == PORT_PM64_BADGE_MOVES, "each badge has its move");
typedef char kTripleDipId[PORT_PM64_BADGE_TRIPLE_DIP == PORT_PM64_BADGE_MIN + 10 ? 1 : -1];
typedef char kBadgesFit[BADGES <= PORT_PM64_BADGE_COUNT + PORT_PM64_BADGE2_COUNT ? 1 : -1];
typedef char kSpinIds[PORT_PM64_BADGE_SPEEDY_SPIN == PORT_PM64_BADGE_MIN + 14 &&
                              PORT_PM64_BADGE_DIZZY_ATTACK == PORT_PM64_BADGE2_MIN
                          ? 1
                          : -1];

int portPm64BadgesActive(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("pm64_badges", 0, 0, 1);
    }
    return sOn != NULL && *sOn != 0 && portPm64Linked() != PM64_NONE && (!portStateSyncOn() || portPm64PartnersActive());
}

int portPm64BadgeCount(void) {
    return BADGES;
}

const Pm64Badge* portPm64BadgeInfo(int i) {
    return i >= 0 && i < BADGES ? &kBadges[i] : NULL;
}

/* badge i's item and icon: the first PORT_PM64_BADGE_COUNT in their range, the rest in the second's */
int portPm64BadgeId(int i) {
    return i < PORT_PM64_BADGE_COUNT ? PORT_PM64_BADGE_MIN + i : PORT_PM64_BADGE2_MIN + (i - PORT_PM64_BADGE_COUNT);
}

int portPm64BadgeIndex(int id) {
    int i = id - PORT_PM64_BADGE_MIN;
    if (i >= 0 && i < PORT_PM64_BADGE_COUNT) {
        return i < BADGES ? i : -1;
    }
    i = id - PORT_PM64_BADGE2_MIN;
    if (i >= 0 && i < PORT_PM64_BADGE2_COUNT) {
        return PORT_PM64_BADGE_COUNT + i < BADGES ? PORT_PM64_BADGE_COUNT + i : -1;
    }
    return -1;
}

const char* portPm64BadgeEnglish(int id) {
    const int i = portPm64BadgeIndex(id);
    return i >= 0 ? kBadges[i].english : "";
}

static const Pm64AttackFx kAttackFx[] = {
    {0, GC_ITEM_ATTACK_FX_R, "SOUND_BADGE_FX_CHIME", "Mario's attacks ring out with a Life Shroom's chime."},
    {1, GC_ITEM_ATTACK_FX_G, "SOUND_BADGE_FX_WHISTLE", "Mario's attacks sound like a slide whistle."},
    {2, GC_ITEM_ATTACK_FX_B, "SOUND_BADGE_FX_BUMP", "Mario's attacks make the sound of a bonked Whacka."},
    {3, GC_ITEM_ATTACK_FX_Y, "SOUND_BADGE_FX_BELL", "Mario's attacks ring like a Bellbell Plant."},
    {4, GC_ITEM_ATTACK_FX_P, "SOUND_BADGE_FX_YOSHI", "Mario's attacks sound like a Yoshi's call."},
};
typedef char kAttackFxFit[sizeof(kAttackFx) / sizeof(kAttackFx[0]) == ATTACK_FX ? 1 : -1];

const Pm64AttackFx* portPm64AttackFx(int k) {
    return k >= 0 && k < ATTACK_FX ? &kAttackFx[k] : NULL;
}

const char* portPm64AttackFxDesc(int id) {
    const int i = portPm64BadgeIndex(id);
    int k;
    for (k = 0; k < ATTACK_FX && i >= 0; k++) {
        if (kAttackFx[k].badge == i) {
            return kAttackFx[k].desc;
        }
    }
    return NULL;
}

int portPm64BadgeText(int id, char* name, size_t nameSize, char* desc, size_t descSize) {
    const int i = portPm64BadgeIndex(id);
    unsigned nameMsg = 0, descMsg = 0;
    Pm64Move m;
    name[0] = desc[0] = '\0';
    if (i < 0) {
        return PM64_WORDS_HOST;
    }
    if (portPm64Move(gPortPm64BadgeMoves[i], &m)) {
        /* (the spin badges' moves have no name in the table: the badge's own, numbered as its description is) */
        nameMsg = m.nameMsg != 0 ? m.nameMsg : m.fullDescMsg != 0 ? PM64_MSG(0x26, m.fullDescMsg & 0xFFFF) : 0;
        descMsg = m.fullDescMsg;
    }
    if (kBadges[i].own == NULL) { /* Attack FX A-E: ours, the sound each plays (the ROM's say only that it changes) */
        return portPm64ItemWords(kBadges[i].english, nameMsg, portPm64AttackFxDesc(id), 0, name, nameSize, desc, descSize);
    }
    return portPm64ItemWords(kBadges[i].english, nameMsg, kBadges[i].own, descMsg, name, nameSize, desc, descSize);
}

void portPm64DizzyStompText(char* name, size_t nameSize, char* desc, size_t descSize) {
    char skip[64];
    Pm64Move m;
    portPm64BadgeText(PORT_PM64_BADGE_DIZZY_STOMP, name, nameSize, desc, descSize);
    portPm64ItemWords("Dizzy Stomp", 0, "A jump that can leave an enemy dizzy.",
                      portPm64Move(gPortPm64BadgeMoves[portPm64BadgeIndex(PORT_PM64_BADGE_DIZZY_STOMP)], &m) ? m.shortDescMsg : 0, skip,
                      sizeof(skip), desc, descSize);
}

static int moveFpOf(int i) {
    Pm64Move m;
    if (portPm64Move(gPortPm64BadgeMoves[i], &m) && m.costFP > 0) {
        return m.costFP; /* (the ROM's own move table: what its text says) */
    }
    return kBadges[i].fp; /* (no ROM linked: the badge kept from a save) */
}

int portPm64BadgeMoveFp(int id) {
    const int i = portPm64BadgeIndex(id);
    return i >= 0 ? moveFpOf(i) : 0;
}
