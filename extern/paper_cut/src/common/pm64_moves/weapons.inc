/* Paper Mario 64's partners' battle moves, third part: each move's own weapon, made of the host move's in whose place it
 * stands. Included after scripts.inc by each game's own file of the partners. */
/* Bow's moves beyond the script (wear, last): Smack's and Fan Smack's slaps plain (Shade Fist burns; PM64's
 * no contact for the fan), the stick-flick help text (Shell Slam's); Outta Sight at Mario, nothing
 * dealt (the script hides him); Spook a fright (the chance set from the meter), no damage */
static const char* helpOf(const BattleWeapon* h);
static void wearBow(const MoveMap* m, BattleWeapon* w) {
    if (m->p != PM64_PARTNER_BOW) {
        return;
    }
    if (m->script == sSmackEvt) {
        w->element = ELEMENT_NORMAL;
        w->burnChance = 0;
        w->burnTime = 0;
        w->acHelpMsg = helpOf(&partyWeapon_NokotarouTsuranukiKoura); /* (Shell Slam's stick flicks) */
        /* (the borrowed-weapon strip: PM64's Smack is a plain slap that a spiky top or front doesn't prick,
           a fiery one still burns; Fan Smack doesn't touch at all: nothing pricks or burns her) */
        w->counterResistFlags = m->weapon == &partyWeapon_VivianCharmKissAttack
                                    ? COUNTER_RESIST_TOP_SPIKY | COUNTER_RESIST_PREEMPTIVE_SPIKY |
                                          COUNTER_RESIST_FRONT_SPIKY | COUNTER_RESIST_FIERY | COUNTER_RESIST_ICY |
                                          COUNTER_RESIST_POISON | COUNTER_RESIST_EXPLOSIVE
                                    : COUNTER_RESIST_TOP_SPIKY | COUNTER_RESIST_FRONT_SPIKY;
        w->special &= ~(SPECIAL_SHATTERS_FREEZE | SPECIAL_FLIPS_BOMB_FLIPPABLE | SPECIAL_GROUNDS_WINGED |
                        SPECIAL_FLIPS_SHELLED);
    } else if (m->script == sOuttaSightEvt) {
        w->hpDamageFn = NULL;
        w->fpDamageFn = NULL;
        memset(&w->sleepChance, 0, (size_t)((char*)w->pad_AE - (char*)&w->sleepChance));
        w->special = SPECIAL_ALWAYS_HITS | SPECIAL_IGNORE_STATUS_VULNERABILITY | SPECIAL_UNGUARDABLE;
        w->counterResistFlags = COUNTER_RESIST_ALL;
        w->acHelpMsg = NULL;
    } else if (m->script == sSpookEvt) {
        w->hpDamageFn = NULL;
        w->fpDamageFn = NULL;
        memset(&w->sleepChance, 0, (size_t)((char*)w->pad_AE - (char*)&w->sleepChance));
        w->frightChance = 100;
        w->element = ELEMENT_NORMAL;
        w->damagePattern = 0;
        w->special = SPECIAL_USABLE_IF_CONFUSED | SPECIAL_UNGUARDABLE;
        w->counterResistFlags = COUNTER_RESIST_ALL;
        w->acHelpMsg = helpOf(&partyWeapon_NokotarouTsuranukiKoura); /* (Shell Slam's stick flicks) */
    }
}

/* the TTYD move h's action-command help text as the game has it (h may be a mapped weapon, worn now: its own) */
static const char* helpOf(const BattleWeapon* h) {
    int i;
    for (i = 0; i < MOVES; i++) {
        if (sMoves[i].weapon == h && sMoves[i].kept) {
            return sMoves[i].own.acHelpMsg;
        }
    }
    return h->acHelpMsg;
}

/* A PM64 move's own weapon: copied from the host's once, then given PM64's FP cost, damage and effects. */
static void wear(MoveMap* m) {
    BattleWeapon* w = &m->ownWeapon;
    const char* help = m->help != NULL ? helpOf(m->help) : NULL;
    Pm64Move pm;
    int i;
    *w = m->own;
    if (m->base != NULL) {
        const char* name = w->name;
        const char* desc = w->description;
        const u16 icon = w->icon;
        *w = m->baseOwn;
        w->name = name;
        w->description = desc;
        w->icon = icon;
    }
    if (m->nameKey[0] != '\0' && portPm64MoveWords(m->p, m->move) != PM64_WORDS_HOST) {
        /* (its own words always: the host's name and explanation tell of the host's move) */
        w->name = m->nameKey;
        w->description = m->descKey;
    }
    {
        /* tests: TTYD_PM64_ACCURACY=<0-100> every PM64 attack that accurate (a fogged stage's or a dizzy
           partner's misses, on demand) */
        static int sAcc = -2;
        if (sAcc == -2) {
            const char* v = getenv("TTYD_PM64_ACCURACY");
            sAcc = v != NULL && v[0] != '\0' ? atoi(v) : -1;
        }
        if (sAcc >= 0 && m->buff == BUFF_NONE) {
            w->baseAccuracy = (u8)(sAcc > 100 ? 100 : sAcc);
        }
    }
    if (m->buff != BUFF_NONE) {
        const int rank = portMemberRank(portMemberOfPm64(m->p));
        w->attackEvtScript = m->buff == BUFF_CHARGE_SELF ? sChargeEvt
                             : m->buff == BUFF_ATK_MARIO ? sTurboChargeEvt
                             : m->buff == BUFF_DEF_MARIO ? sWaterBlockEvt
                                                         : sCloudNineEvt;
        w->hpDamageFn = NULL;
        w->fpDamageFn = NULL;
        memset(&w->sleepChance, 0, (size_t)((char*)w->pad_AE - (char*)&w->sleepChance));
        w->special = SPECIAL_ALWAYS_HITS | SPECIAL_IGNORE_STATUS_VULNERABILITY | SPECIAL_UNGUARDABLE;
        w->counterResistFlags = COUNTER_RESIST_ALL;
        w->targetPropertyFlags = TARGET_PROP_START_OWN_SIDE;
        w->targetWeightFlags = 0;
        w->acHelpMsg = NULL;
        w->targetClassFlags = TARGET_CLASS_NO_TREE_OR_SWITCH | TARGET_CLASS_NO_SYSTEM_UNIT |
                              TARGET_CLASS_NO_OPPOSING_ALLIANCE | TARGET_CLASS_MAIN_PARTS | TARGET_CLASS_SINGLE;
        if (m->buff == BUFF_CHARGE_SELF) {
            w->targetClassFlags |= TARGET_CLASS_ONLY_SELF;
            w->chargeStrength = rank >= 2 ? 3 : 2;
        } else {
            w->targetClassFlags |= TARGET_CLASS_ONLY_MARIO | TARGET_CLASS_NO_SELF;
            if (m->buff == BUFF_ATK_MARIO) {
                w->atkChangeChance = 100;
                w->atkChangeTime = 3;
                w->atkChangeStrength = 1;
            } else if (m->buff == BUFF_DEF_MARIO) {
                w->defChangeChance = 100;
                w->defChangeTime = 3;
                w->defChangeStrength = 1;
            } else {
                w->dodgyChance = 100;
                w->dodgyTime = 3;
            }
        }
    }
    if (m->script != NULL && m->buff == BUFF_NONE) {
        /* PM64's move has only what its row says (fx, damage, the script's own copies): nothing of the borrowed
           TTYD weapon's statuses (Mini-Egg's Tiny, Ground Pound's, Fiery Jinx's burn...), element, defense piercing,
           flipping, grounding, diminishing or always-hitting is kept; the fx flags below put back PM64's own */
        memset(&w->sleepChance, 0, (size_t)((char*)w->pad_AE - (char*)&w->sleepChance));
        w->element = ELEMENT_NORMAL;
        w->special &= SPECIAL_BADGE_BUFFABLE | SPECIAL_STATUS_BUFFABLE | SPECIAL_CHARGE_BUFFABLE | SPECIAL_ATTACK_FX |
                      SPECIAL_USABLE_IF_CONFUSED | SPECIAL_UNGUARDABLE;
        /* nor Love Slap's slap reactions (Electro Dash's hosts): btldefaultevt_Damage returns from patterns 21 and
           22 before its KO check (Love Slap's own last slap, 23 / 24, knocks out), so a foe Electro Dash took to
           0 HP stayed standing (playtest 1: Dull Bones at 0 HP still attacking); PM64's is a plain hurt */
        if (w->damagePattern >= 21 && w->damagePattern <= 24) {
            w->damagePattern = 0;
        }
    }
    if (m->script != NULL) {
        /* the port's choreography; Shell Toss's hold-and-release command and its help text */
        w->attackEvtScript = (EvtWord*)m->script;
        /* the command's help text: the TTYD move whose command kind the script sets up (its row's help) */
        if (m->help != NULL) {
            w->acHelpMsg = help;
        }
        if (m->targets == TARGETS_ALL) {
            w->targetClassFlags = (w->targetClassFlags & ~TARGET_CLASS_SINGLE) | TARGET_CLASS_MULTIPLE;
        } else if (m->targets == TARGETS_ANY_ONE) {
            /* (any one enemy: in the air or on the ceiling too) */
            w->targetClassFlags = (w->targetClassFlags & ~TARGET_CLASS_MULTIPLE) | TARGET_CLASS_SINGLE;
            w->targetPropertyFlags &= ~(TARGET_PROP_NO_CEILING | TARGET_PROP_NO_FLOATING);
        } else if (m->targets == TARGETS_NO_CEILING) {
            w->targetPropertyFlags |= TARGET_PROP_NO_CEILING;
        }
        if (m->dmg[1] != 0) {
            w->hpDamageFn = weaponGetPowerFromPartyAttackLv;
        }
    }
    if (m->fx & FX_SINGLE) {
        w->targetClassFlags = (w->targetClassFlags & ~TARGET_CLASS_MULTIPLE) | TARGET_CLASS_SINGLE;
    }
    if (m->fx & FX_GROUND) {
        w->targetPropertyFlags |= TARGET_PROP_NO_FLOATING | TARGET_PROP_NO_CEILING;
    }
    if (m->fx & FX_FIRE) {
        w->element = ELEMENT_FIRE;
        w->burnChance = 0;
        w->burnTime = 0;
    }
    if (m->fx & FX_DIZZY) {
        w->hpDamageFn = NULL;
        w->fpDamageFn = NULL;
        w->dizzyChance = 100;
        w->dizzyTime = 2;
    }
    if (portPm64MoveByDesc(portPm64MoveFullMsg(m->p, m->move), &pm) >= 0) {
        w->baseFpCost = (s8)pm.costFP;
    }
    if (m->dmg[1] != 0 && w->hpDamageFn == weaponGetPowerFromPartyAttackLv) {
        for (i = 0; i < 6; i++) {
            w->hpDamageWork[i] = (u32)m->dmg[i];
        }
    }
    if (m->fx & FX_SHOCK) {
        w->element = ELEMENT_ELECTRIC;
        w->special |= SPECIAL_PIERCES_DEFENSE;
        /* PM64: a shock attack never takes an electrified target's contact shock */
        w->counterResistFlags |= COUNTER_RESIST_ELECTRIC;
        /* (Electro Dash: a spiky top or front doesn't prick Watt either, as in PM64) */
        w->counterResistFlags |= COUNTER_RESIST_TOP_SPIKY | COUNTER_RESIST_FRONT_SPIKY;
    }
    if (m->fx & FX_CONTACT) {
        w->element = ELEMENT_NORMAL;
        w->special &= ~(SPECIAL_SHATTERS_FREEZE | SPECIAL_FLIPS_BOMB_FLIPPABLE | SPECIAL_GROUNDS_WINGED);
        w->counterResistFlags = COUNTER_RESIST_TOP_SPIKY;
    }
    if (m->fx & FX_JUMP) {
        w->special |= SPECIAL_FLIPS_SHELLED | SPECIAL_GROUNDS_WINGED;
        /* PM64's jumps take a spiky top, not a spiky front: TTYD's own jumps' (Goombella's Headbonk); Belly
         * Flop's borrowed Shade Fist had it the other way round */
        w->counterResistFlags = COUNTER_RESIST_PREEMPTIVE_SPIKY | COUNTER_RESIST_FRONT_SPIKY;
    }
    if (m->fx & FX_BLAST) {
        w->element = ELEMENT_EXPLOSION;
        w->special |= SPECIAL_FLIPS_BOMB_FLIPPABLE;
    }
    if (m->fx & FX_WATER) {
        w->element = ELEMENT_NORMAL;
        w->burnChance = 0;
        w->burnTime = 0;
    }
    if (m->fx & FX_NO_CONTACT) {
        w->counterResistFlags = COUNTER_RESIST_ALL;
    }
    if (m->fx & FX_PARALYZE) {
        w->stopChance = w->dizzyChance;
        w->stopTime = 3;
        w->dizzyChance = 0;
        w->dizzyTime = 0;
    }
    wearBow(m, w);
    if (sHeldDmg.w == w) {
        /* (the meter's damage this use, kept over the per-frame re-wear until the move ends) */
        for (i = 0; i < 6; i++) {
            w->hpDamageWork[i] = sHeldDmg.v[i];
        }
    }
}

static void initOwnWeapons(void) {
    int i;
    for (i = 0; i < MOVES; i++) {
        MoveMap* m = &sMoves[i];
        if (!m->kept) {
            m->own = *m->weapon;
            if (m->base != NULL) {
                m->baseOwn = *m->base;
            }
            snprintf(m->nameKey, sizeof(m->nameKey), "pm64_mv_%d_%d", m->p, m->move);
            snprintf(m->descKey, sizeof(m->descKey), "pm64_desc_%d_%d", m->p, m->move);
            m->kept = 1;
        }
        wear(m);
    }
}

/* the worn PM64 move (its sMoves row) the battle menu chose, -1 none */
static int selectedMove(void) {
    const BattleWeapon* sel = _battleWorkPointer != NULL ? BattleGetSelectWeapon(_battleWorkPointer) : NULL;
    int i;
    for (i = 0; sel != NULL && i < MOVES; i++) {
        if (&sMoves[i].ownWeapon == sel || (sMoves[i].weapon == sel && portPm64MoveWorn(i))) {
            return i;
        }
    }
    return -1;
}
