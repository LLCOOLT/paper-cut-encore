/* The Enhancements settings (port/include/port/gameplus.h): their keys, defaults and limits, and a value by its key.
 * Nothing of the game: cut out of port/src/common/gameplus_pc.c, gameplus2_pc.c and rules_pc.c, unchanged but for each
 * "declared" being its function's own. */
#include "port/dojo.h" /* (no assist while the dojo's battles run: portGameplus) */
#include "port/gameplus.h"
#include "port/rules.h"
#include "port/settings.h"

#include <stddef.h>
#include <string.h>

int portOneSwitchAutoCommands(void); /* port/one_switch.h, which has the controller's types too */

/* the second batch's settings: key, default, range */
static const struct {
    const char* key;
    int def, min, max;
} kSettings2[] = {
    {"badge_loadouts", 0, 0, 1},
    {"coop_own_badges", 0, 0, 1}, /* co-op players 2-4's own badge sets (portCoopPartnerBadges) */
    {"storage_anywhere", 0, 0, 1},
    {"walk_boost", 1, 0, 1}, /* Sprint: on by default (0.6.0; only while its control is held) */
    {"walk_boost_speed", 150, 110, 200},
    {"walk_boost_key", 0, 0, 3},
    {"walk_boost_pad", 0, 0, 3},
    {"coin_multiplier", 0, 0, 4},
    {"exp_multiplier", 0, 0, 4},
    {"collectible_tracker", 0, 0, 4},
    {"collectible_tracker_scope", 0, 0, 2}, /* PORT_COLLECT_ROOM... */
    {"side_bar_counters", 3, 0, 3},         /* 0 off, else PORT_COLLECT_ROOM... + 1 (side_bars.cpp) */
    {"fast_field_text", 0, 0, 1},
    {"jukebox", 0, 0, 1},
    {"sell_helper", 0, 0, 1},
};
void portGameplus2Declare(void) {
    static int declared;
    size_t i;
    if (declared) {
        return;
    }
    declared = 1;
    for (i = 0; i < sizeof(kSettings2) / sizeof(kSettings2[0]); i++) {
        portSettingsDeclare(kSettings2[i].key, kSettings2[i].def, kSettings2[i].min, kSettings2[i].max);
    }
}

static const struct {
    const char* key;
    int def, min, max;
} kRules[] = {
    /* the remake's item and badge data */
    {"rules_sleepy_sheep", 0, 0, 1},  /* Sleepy Sheep: 3 turns of sleep (was 5) */
    {"rules_power_lift", 0, 0, 1},    /* Power Lift: 4 arrows a point (was 5) */
    {"rules_sweet_treat", 0, 0, 1},   /* Sweet Treat: 2 Poison Mushrooms (was 3) */
    {"rules_mystery_box", 0, 0, 1},   /* Mystery: the remake's pool, better after chapter 4 */
    {"rules_lottery", 0, 0, 1},       /* the lottery's first prizes swapped (Lucky Day first) */
    {"rules_pit_shop", 0, 0, 1},      /* Charlieton in the Pit: Ultra Shroom and Jammin' Jelly too */
    {"rules_trouble_coins", 0, 0, 1}, /* a Trouble's 20-coin reward is 30 */
    {"rules_boss_coins", 0, 0, 1},    /* bosses pay 50/100/200 coins (Bonetail 999) */
    {"rules_flee_coins", 0, 0, 1},    /* running away drops no coins */
    {"rules_hazard_pierce", 0, 0, 1}, /* stage hazards go through defense */
    {"rules_deep_sleep", 0, 0, 1},    /* a hit seldom wakes a sleeper, Mario's side's own never (was 50 %) */
    /* the remake's enemy rules */
    {"rules_bomb_no_sp", 0, 0, 1},       /* a Bob-omb that blows up (not knocked out) gives no Star Points */
    {"rules_buzzy_blast", 0, 0, 1},      /* Buzzies and Spike Tops are immune to explosions */
    {"rules_flower_fuzzy", 0, 0, 1},     /* Flower Fuzzies go for Mario (his FP) only */
    {"rules_bandit_returns", 0, 0, 1},   /* what a Bandit stole comes back when the battle ends */
    {"rules_spider_strike", 0, 0, 1},    /* Piders and Arantulas easier to First Strike */
    {"rules_swoopula_swoop", 0, 0, 1},   /* Swoopulas also Swoop: a plain hit, no drain */
    {"rules_chomp_still", 0, 0, 1},      /* Chain Chomps stop hopping while a jump is aimed at them */
    /* the battle screen's information (output only) */
    {"battle_fp_preview", 0, 0, 1},  /* the FP gauge blinks over a move that costs FP */
    {"battle_sp_grey", 0, 0, 1},     /* Special greyed when no Special is affordable */
    {"spring_jump_cue", 0, 0, 1},    /* a sound as Spring Jump's timing window opens */
    {"battle_immune_cross", 0, 0, 1}, /* statuses the target can't take crossed out over it */
    {"rules_audience_pause", 0, 0, 1}, /* the battle menu waits while the audience throws */
    {"rules_sp_fill_wait", 0, 0, 1},   /* the enemy turn waits for the Star Power fill */
    {"rules_doopliss", 0, 0, 1},       /* Doopliss: a full Run Away gauge while he can't be hurt, up again in the second fight until Vivian has joined */
    {"rules_doopliss_shed", 0, 0, 1},  /* Doopliss's surprise attack in the Twilight Trail shed takes 1 HP */
    {"rules_glitz_conditions", 0, 0, 1}, /* Glitz Pit: Iron Adonises want a partner move, Rawk Hawk nothing, no SP from the cake */
    {"rules_tremor_stagehand", 0, 0, 1}, /* a stagehand carries a helpless partner away from a quake */
    {"less_flashing", 0, 0, 1},        /* flash effects at a quarter of their strength */
    /* bosses */
    {"rules_retattle", 0, 0, 1}, /* a boss's second fight hides its HP until tattled again */
    /* 0.7.1's */
    {"rules_glitz_pay", 0, 0, 1},        /* Glitz Pit: paid by the team beaten, a bonus for the condition kept */
    {"rules_hurt_mercy", 0, 0, 1},       /* the theatre goes easier on a hurt Mario */
    {"rules_audience_gifts", 0, 0, 1},   /* the audience throws less often, and better things */
    {"rules_status_turns", 0, 0, 1},     /* shorter poison, sleep and stop from enemies */
    {"rules_run_streak", 0, 0, 1},       /* running away in a row gets harder */
    {"rules_glitz_clear_head", 0, 0, 1}, /* Glitz Pit: no confusion in a match with a condition */
    {"rules_merlee_99", 0, 0, 1},        /* Merlee gives no Star Points at level 99 */
    {"rules_enemy_levels", 0, 0, 1},     /* some enemies at the linked remake's levels */
    {"rules_badge_prices", 0, 0, 1},     /* badges at the linked remake's prices */
    /* players' wishes */
    {"balanced_badges", 0, 0, 1},    /* one Power Rush / Mega Rush counts, Charge to +5, Power Lift to +3 */
    {"no_stage_hazards", 0, 0, 1},   /* attacks never bring the scenery down or set off the stage's jets */
    {"no_audience_throws", 0, 0, 1}, /* the audience never throws anything */
    {"less_shake", 0, 0, 1},         /* screen shakes at a third of their size */
    {"spring_jump_standing", 0, 0, 1}, /* the Spring Jump only from standing, not out of a landing */
    {"auto_win_weak", 0, 0, 1},      /* touching a field enemy 10 levels below Mario wins at once */
    {"story_mode", 0, 0, 2},         /* battles play themselves (2: ordinary field fights won at once too) */
};
void portRulesDeclare(void) {
    static int sDeclared;
    size_t i;
    if (sDeclared) {
        return;
    }
    sDeclared = 1;
    for (i = 0; i < sizeof(kRules) / sizeof(kRules[0]); i++) {
        portSettingsDeclare(kRules[i].key, kRules[i].def, kRules[i].min, kRules[i].max);
    }
}

/* every Enhancements setting: key, default, range */
static const struct {
    const char* key;
    int def, min, max;
} kSettings[] = {
    {"quick_swap", 0, 0, 1},
    {"bigger_bag", 0, 0, 2}, /* Bag size: 0 original (10), 1 20, 2 the remake's 15 (20 with the Strange Sack) */
    {"partner_revive", 0, 0, 1},
    {"levelup_dpad", 0, 0, 1},
    {"heal_all_partners", 0, 0, 1},
    {"shared_partner_hp", 0, 0, 1}, /* the partners in one place share one HP (port/look_hp.h) */
    {"save_no_prompt", 0, 0, 1},
    {"difficulty", 0, 0, 4}, /* 4: Legend (port/include/port/legend_mode.h) */
    {"difficulty_enemy_hp", 100, 25, 300},
    {"difficulty_enemy_attack", 100, 25, 300},
    {"ac_attack_assist", 0, 0, 3}, /* 3: by command type (port/include/port/dojo.h) */
    {"ac_guard_assist", 0, 0, 3},
    {"ac_fast_timing", 0, 0, 1}, /* the team attacks' (and PM64 partners') quicker pace: off, a fair human pace */
    {"remake_balance", 0, 0, 1},
    {"fast_battle_menus", 0, 0, 1},
    {"gameover_retry", 0, 0, 1},
    {"skip_scenes", 0, 0, 2}, /* Skip scenes: 0 off, 1 those seen (the remake's), 2 always (the first time too) */
    {"fast_travel", 0, 0, 1},
    {"new_game_plus", 0, 0, 3},
    {"pit_plus", 0, 0, 1},
    {"glitz_pit_kind", 0, 0, 1},
    {"battle_popups", 0, 0, 1},
    {"free_tattle", 0, 0, 1},
    {"playable_luigi", 0, 0, 6}, /* Play as: 0 Mario, 1 Luigi, 2 Peach, 3 Bowser (4..6, an older build's: Mario, settings_layout.cpp) */
    {"luigi_high_jump", 1, 0, 1}, /* (on: it only acts while Luigi is the pick; luigi_jump_pc.c) */
    {"new_game_plus_from", 1, 1, 4},
    {"start_in_rogueport", 0, 0, 1}, /* (0.5.0's earlier switch: 1 now means rogueport_start Always) */
    {"rogueport_start", 0, 0, 2},    /* Start in Rogueport: 0 off (the original file menu), 1 offered, 2 always */
    {"stat_caps", 0, 0, 2},          /* Stat caps: 0 original (200/200/99), 1 doubled, 2 up to 999 */
    {"luigi_partners", 0, 0, 2},     /* Luigi's partners: 0 off, 1 on (2: an older build's Luigi & his partners: aliased at load, luigi_setting_pc.c) */
};
void portGameplusDeclare(void) {
    static int sDeclared;
    size_t i;
    if (sDeclared) {
        return;
    }
    sDeclared = 1;
    for (i = 0; i < sizeof(kSettings) / sizeof(kSettings[0]); i++) {
        portSettingsDeclare(kSettings[i].key, kSettings[i].def, kSettings[i].min, kSettings[i].max);
    }
    portGameplus2Declare();
    portRulesDeclare(); /* rules_pc.c */
}

int portGameplus(const char* key) {
    int* v;
    portGameplusDeclare();
    v = portSettingsFind(key);
    if (key[0] == 'a' && key[1] == 'c' && (strcmp(key, "ac_attack_assist") == 0 || strcmp(key, "ac_guard_assist") == 0)) {
        /* the dojo's battles judge the player's own presses: no assist while they run (the setting itself left
           as it is, so it is the player's again however the dojo ends) */
        if (portDojoRunning()) {
            return 0;
        }
        /* story mode's battles (port/include/port/rules.h): their action commands and guards automatic */
        if (portStoryModeBattle() || portOneSwitchAutoCommands()) {
            return 2; /* (and one-switch play's: core/include/port/one_switch.h) */
        }
    }
    return v != NULL ? *v : 0;
}
