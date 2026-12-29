/* Sticker Star's Things (core/include/port/ss_thing_list.h). */
#include "port/ss_thing_list.h"

#include <stddef.h>

#include "port/gc_numbers.h"

const PortSsThing gPortSsThings[PORT_SS_THINGS] = {
    {"Fan", "A Thing. Its gale hits all foes for 3 and can blow them away.",
     "/Graphics/robj/ROBJ_Fan.bcrez", "A_1|S_2|A_G_loop|A_G|S_1", "STRM_BGM_BTL_ELECTRIC_FAN", "SFX_ITEM_ICE_WIND1",
     GC_ITEM_DIZZY_DIAL, PORT_SS_THING_CHAPTER_1, 25, PORT_SS_THING_MOVE_FRONT, 90.0f, 50,
     3, 0, PORT_SS_THING_GROUNDS, .gale = 60},
    {"Scissors", "A Thing. Snips all foes for 6, right through Defense.",
     "/Graphics/robj/ROBJ_Scissors01.bcrez", "A_1|A_E|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_SCISSORS_1",
     "SFX_ITEM_KIRAKIRA_FALL1", GC_ITEM_SHOOTING_STAR, PORT_SS_THING_CHAPTER_1, 30, PORT_SS_THING_MOVE_SWEEP, 80.0f, 40,
     6, 0, PORT_SS_THING_PIERCES},
    {"Trumpet", "A Thing. A blast hits all foes for 4 and makes them dizzy.",
     "/Graphics/robj/ROBJ_Trumpet.bcrez", "A_1|A_2|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_TRUMPETS", "SFX_ITEM_HORROR1",
     GC_ITEM_FRIGHT_MASK, PORT_SS_THING_CHAPTER_2, 30, PORT_SS_THING_MOVE_FRONT, 80.0f, 50,
     4, 0, 0, .dizzy = {90, 2}},
    {"Lightbulb", "A Thing. A blinding flash: 2 damage, all foes dizzy 3 turns.",
     "/Graphics/robj/ROBJ_Lamp.bcrez", "A_1|A_2|A_G_loop|A_G|S_2|S_1", NULL, "SFX_BTL_THUNDERS_ATTACK3", GC_ITEM_THUNDER_BOLT,
     PORT_SS_THING_CHAPTER_2, 25, PORT_SS_THING_MOVE_OVER, 60.0f, 45,
     2, 0, 0, .dizzy = {100, 3}},
    {"Bowling Ball", "A Thing. Rolls into foes on the ground for 8; flips shells.",
     "/Graphics/robj/ROBJ_Bowling.bcrez", "A_1|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_BOWLING_1", "SFX_ITEM_QUAKE1",
     GC_ITEM_POW_BLOCK, PORT_SS_THING_CHAPTER_3, 40, PORT_SS_THING_MOVE_ROLL, 40.0f, 35,
     8, 0, PORT_SS_THING_FLIPS | PORT_SS_THING_ON_GROUND},
    {"Sponge", "A Thing. You and your partner: 15 HP, 10 FP and Defense +1.",
     "/Graphics/robj/ROBJ_Sponge.bcrez", "A_1|A_2|A_G_loop|A_G|S_2|S_1", NULL, "SFX_ITEM_HP_FP_CHANGE1", GC_ITEM_ULTRA_SHROOM,
     PORT_SS_THING_CHAPTER_3, 35, PORT_SS_THING_MOVE_SELF, 50.0f, 40,
     0, 0, PORT_SS_THING_HEALS, .defense = {1, 3}, .hp = 15, .fp = 10},
    {"Baseball Bat", "A Thing. A home-run swing: 14 damage to one foe, through Defense.",
     "/Graphics/robj/ROBJ_Bat.bcrez", "A_1|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_BASEBALL", "SFX_MOBJ_POW_BLOCK1",
     GC_ITEM_POWER_PUNCH, PORT_SS_THING_CHAPTER_4, 45, PORT_SS_THING_MOVE_SWING, 60.0f, 35,
     14, 0, PORT_SS_THING_PIERCES | PORT_SS_THING_GROUNDS | PORT_SS_THING_ONE_FOE}, /* (a bat a little taller than Mario) */
    {"Pocket Lighter", "A Thing. 5 fire damage to all foes, and it burns them.",
     "/Graphics/robj/ROBJ_Zippo.bcrez", "A_1|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_FIRE_LIGHTER_BURN", "SFX_ITEM_FIRE_FLOWER1",
     GC_ITEM_FIRE_FLOWER, PORT_SS_THING_CHAPTER_5, 40, PORT_SS_THING_MOVE_OVER, 60.0f, 50,
     5, PORT_SS_THING_FIRE, 0, .burn = {100, 3}},
    {"Shaved Ice", "A Thing. 4 ice damage to all foes, and it can freeze them.",
     "/Graphics/robj/ROBJ_Shaved_ice.bcrez", "A_1|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_ICE", "SFX_ITEM_ICE_THUNDER_FALL1",
     GC_ITEM_ICE_STORM, PORT_SS_THING_CHAPTER_6, 40, PORT_SS_THING_MOVE_OVER, 70.0f, 50,
     4, PORT_SS_THING_ICE, 0, .freeze = {80, 2}},
    {"Battery", "A Thing. 7 electric damage to all foes, right through Defense.",
     "/Graphics/robj/ROBJ_Battery_1.bcrez", "A_1|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_BATTERY_1", "SFX_BTL_THUNDERS_ATTACK4",
     GC_ITEM_THUNDER_RAGE, PORT_SS_THING_CHAPTER_6, 50, PORT_SS_THING_MOVE_OVER, 60.0f, 50,
     7, PORT_SS_THING_ELECTRIC, PORT_SS_THING_PIERCES},
    {"Pocket Watch", "A Thing. Stops time: no foe can move for 4 turns.",
     "/Graphics/robj/ROBJ_PocketWatch.bcrez", "A_1|A_G_loop|A_G|S_2|S_1", "STRM_BGM_M_ART_CLOCK", "SFX_ITEM_STOP_WATCH1",
     GC_ITEM_STOPWATCH, PORT_SS_THING_CHAPTER_7, 60, PORT_SS_THING_MOVE_OVER, 60.0f, 50,
     0, 0, 0, .stop = {100, 4}},
};
