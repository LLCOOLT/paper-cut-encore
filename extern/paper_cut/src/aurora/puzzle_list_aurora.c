/* The battle puzzles (core/include/port/battlex.h): the list, the goals as words, the results kept in <user>/puzzles.txt,
 * today's, and what is being played. Each is one of the game's own battles (an entry of its area's battle table) with a
 * set-up of Mario and a goal. The fight itself, and how it is judged, is the game's side's (core/include/port/puzzle_list.h;
 * Paper Cut's: port/src/aurora/puzzles_aurora.c, whose first comment tells of the tracks). */
#include "port/puzzle_list.h"

#include "port/battle_maker.h"
#include "port/date_seed.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gc_numbers.h"
#include "port/replay.h"
#include "port/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The areas: the puzzle map, the map whose files it reads */


const PortPuzzleArea gPortPzAreas[A_COUNT] = {
    {"tik_q0", "tik_02"}, {"hei_q0", "hei_10"}, {"gon_q0", "gon_11"}, {"gor_q0", "gor_00"},
    {"jin_q0", "jin_04"}, {"mri_q0", "mri_20"}, {"dou_q0", "dou_01"}, {"muj_q0", "muj_12"},
    {"eki_q0", "eki_02"}, {"rsh_q0", "rsh_06_a"}, {"bom_q0", "bom_03"}, {"moo_q0", "moo_01"},
    {"aji_q0", "aji_00"}, {"gra_q0", "gra_01"}, {"pik_q0", "pik_03"}, {"las_q0", "las_26"},
};

/* Mario's tiers: level, HP, FP, boots, hammer, the partner's rank, Star Powers, SP */

const PortPuzzleTier gPortPzTiers[PORT_PZ_TIERS] = {
    {1, 10, 5, 1, 1, 0, 0x00, 0},       /* 0: the prologue */
    {5, 20, 10, 1, 1, 0, 0x03, 200},    /* 1: chapter 1 */
    {10, 25, 15, 2, 1, 1, 0x07, 300},   /* 2: chapters 2-3 */
    {15, 30, 25, 2, 2, 1, 0x1F, 400},   /* 3: chapters 4-5 */
    {22, 40, 35, 2, 2, 2, 0x3F, 500},   /* 4: chapter 6-7 */
    {30, 60, 50, 3, 3, 2, 0xFF, 700},   /* 5: chapter 8 */
};

/* A Master variant: what it changes (0: the puzzle's own) */


#define NI PORT_PUZZLE_NO_ITEMS
#define ND PORT_PUZZLE_NO_DAMAGE
#define NJ PORT_PUZZLE_NO_JUMP
#define NH PORT_PUZZLE_NO_HAMMER
#define NS PORT_PUZZLE_NO_SPECIAL

#define P(name, hint, foes, diff, turns, flags) {name, hint, foes, diff, turns, flags}

/* a v2 puzzle's goal: name, hints, foes, difficulty, track, goal kind and its argument, its object's name, turns,
   par, flags, Superguards asked, a Master variant */
#define V(name, hint, hint2, foes, diff, track, goal, arg, goalName, turns, par, flags, sg, master)                    \
    {name, hint, foes, diff, turns, flags, PORT_PUZZLE_TRACK_##track, PORT_PUZZLE_GOAL_##goal, arg, sg, par, 1,     \
     hint2, goalName, master}

const PortPuzzle gPortPzPuzzles[] = {
    /* 1: the basics */
    {P("First Steps", "Jump on it: a timed press lands the second hit.", "a Goomba", 1, 1, ND), A_TIK, 14, 0, 1},
    {P("Spike Sense", "Spikes on top: the hammer, then.", "a Spiky Goomba", 1, 1, NJ), A_TIK, 16, 0, 1},
    {P("Two at Once", "Mario takes one, Goombella the other. Mind the spikes.", "two Spiky Goombas", 1, 1, 0),
     A_TIK, 5, 0, 1},
    {P("Wings First", "A jump clips its wings; a timed press lands the second hit.", "a Paragoomba", 1, 1, NH), A_TIK,
     15, 0, 1},
    {P("Paper Thin", "Both of you, on the same one.", "a Spinia", 1, 1, 0), A_TIK, 6, 0, 1},
    {P("Shell Shock", "Turn the Koopa over first; then it's soft.", "a Koopa Troopa and a Goomba", 1, 2, 0), A_HEI, 6,
     1, 2, {GC_ITEM_POWER_BOUNCE}},
    {P("Bristle Wall", "Piercing Blow goes through defence.", "two Bristles", 1, 2, NJ), A_HEI, 11, 1, 1,
     {GC_ITEM_PIERCING_BLOW}},
    {P("Fuzzy Swarm", "Hit the whole row at once.", "four Fuzzies", 1, 2, 0), A_HEI, 22, 1, 1,
     {GC_ITEM_QUAKE_HAMMER, GC_ITEM_MULTIBOUNCE}},
    {P("Gold Rush", "Charge first; it can't run from a charged hammer.", "the Gold Fuzzy", 1, 3, 0), A_HEI, 19, 1, 2,
     {GC_ITEM_POWER_SMASH, GC_ITEM_CHARGE}, {GC_ITEM_MUSHROOM}},
    {P("Bone Dry", "One item does it.", "four Dull Bones", 1, 1, 0), A_GON, 7, 1, 2, {0}, {GC_ITEM_FIRE_FLOWER}},
    /* 2: chapters 1-2 */
    {P("Red Alert", "The red one leads: down it first, then sweep the rest.", "Red Bones and four Dull Bones", 2, 2,
       0), A_GON, 6, 1, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_JUMP}, {GC_ITEM_FIRE_FLOWER}},
    {P("Flying Circus", "Bounce from one to the next.", "three Paratroopas", 2, 1, NH), A_GON, 18, 1, 1,
     {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_JUMP}},
    {P("Dragon's Bark", "Charge, and save the Star Power for Sweet Treat.", "Hooktail", 2, 5, 0), A_GON, 20, 1, 2,
     {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_JUMP, GC_ITEM_CHARGE, GC_ITEM_DEFEND_PLUS},
     {GC_ITEM_FIRE_FLOWER, GC_ITEM_THUNDER_RAGE, GC_ITEM_SUPER_SHROOM, GC_ITEM_SUPER_SHROOM}},
    {P("Crumpled", "He hits hard but can't take much: all in.", "Lord Crump", 2, 2, 0), A_GOR, 2, 1, 1,
     {GC_ITEM_POWER_JUMP, GC_ITEM_POWER_SMASH}, {GC_ITEM_POWER_PUNCH}},
    {P("Kingdom of Ink", "Its arms first, or the head is out of reach.", "Blooper", 2, 3, 0), A_TIK, 3, 2, 2,
     {GC_ITEM_POWER_SMASH, GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}, {GC_ITEM_THUNDER_RAGE}},
    {P("Spider Den", "They come down to bite: a bounce across all four.", "four Piders", 2, 2, 0), A_MRI, 8, 2, 5,
     {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}},
    {P("Pale Garden", "Biting plants don't like the cold.", "four Pale Piranhas", 2, 2, NJ), A_MRI, 10, 2, 5,
     {GC_ITEM_ICE_SMASH, GC_ITEM_QUAKE_HAMMER}, {GC_ITEM_ICE_STORM}},
    {P("Shield Wall", "The little ones shield the big one: clear them first.", "three Yuxes", 2, 3, 0), A_MRI, 14,
     2, 1, {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}, {GC_ITEM_THUNDER_RAGE}},
    {P("X-Factor", "Two X-Nauts: no time to waste.", "two X-Nauts", 2, 1, ND), A_MRI, 6, 2, 4,
     {GC_ITEM_POWER_BOUNCE, GC_ITEM_DAMAGE_DODGE}},
    {P("Grapple Tackle", "Its Mini-Yuxes heal it; strike when they're gone.", "Magnus von Grapple", 2, 5, 0), A_MRI,
     20, 2, 5, {GC_ITEM_POWER_SMASH, GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_CHARGE},
     {GC_ITEM_THUNDER_RAGE, GC_ITEM_SUPER_SHROOM}},
    /* 3: chapters 3-4 */
    {P("Hard Hats", "They're hard on top; turn them over.", "four Buzzy Beetles", 3, 3, 0), A_JIN, 22, 2, 2,
     {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_BOUNCE}},
    {P("Spiked Hats", "No jumping on these.", "two Spike Tops", 3, 2, NJ), A_JIN, 23, 2, 2,
     {GC_ITEM_PIERCING_BLOW, GC_ITEM_QUAKE_HAMMER}},
    {P("Air Raid", "Clip both their wings, then they're grounded.", "a Paragoomba and a Paratroopa", 3, 1, NH), A_GON,
     13, 2, 1, {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}},
    {P("Atomic Boo", "One big Boo is still a Boo: patience, and Star Power.", "the Atomic Boo", 3, 6, 0), A_JIN, 7, 3,
     5, {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_JUMP, GC_ITEM_POWER_PLUS, GC_ITEM_CHARGE}, {GC_ITEM_THUNDER_RAGE, GC_ITEM_ULTRA_SHROOM}},
    {P("Mirror Match", "He copies you: hit before he's ready.", "Doopliss", 3, 6, 0), A_JIN, 5, 3, 6,
     {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_BOUNCE, GC_ITEM_POWER_PLUS}, {GC_ITEM_FIRE_FLOWER, GC_ITEM_ULTRA_SHROOM}},
    {P("Hot Foot", "Fight fire with ice.", "four Lava Bubbles", 3, 1, 0), A_DOU, 5, 3, 4, {GC_ITEM_ICE_SMASH},
     {GC_ITEM_ICE_STORM}},
    {P("Short Fuse", "Too slow and they go off; win before they do.", "four Bulky Bob-ombs", 3, 2, ND), A_DOU, 16, 3,
     4, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_HAMMER_THROW}, {GC_ITEM_THUNDER_RAGE}},
    {P("Blaster Duo", "Their shells are tough; their cannons tougher.", "two Bill Blasters", 3, 3, 0), A_DOU, 19, 3, 3,
     {GC_ITEM_PIERCING_BLOW, GC_ITEM_POWER_PLUS}},
    {P("Ember Glow", "Cold steel puts them out.", "three Embers", 3, 2, 0), A_DOU, 3, 3, 2,
     {GC_ITEM_ICE_SMASH, GC_ITEM_MULTIBOUNCE}},
    {P("Flying Hard Hats", "Knock them out of the air first.", "three Parabuzzies", 3, 2, 0), A_DOU, 12, 3, 2,
     {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}},
    /* 4: chapters 5-6 */
    {P("Bone Collector", "His weapons first; his bones last.", "Cortez", 4, 7, 0), A_MUJ, 4, 3, 4,
     {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_BOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_CHARGE, GC_ITEM_DEFEND_PLUS},
     {GC_ITEM_THUNDER_RAGE, GC_ITEM_ULTRA_SHROOM, GC_ITEM_MAPLE_SYRUP}},
    {P("Crump's Crew", "Scatter the X-Nauts, then the boss.", "Lord Crump and his X-Nauts", 4, 4, 0), A_MUJ, 5, 3, 3,
     {GC_ITEM_QUAKE_HAMMER, GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}, {GC_ITEM_EARTH_QUAKE}},
    {P("Static Cling", "Touch them and you get a shock: Zap Tap's the other way round.", "three Dark Puffs", 4, 2, 0),
     A_EKI, 6, 4, 4, {GC_ITEM_HAMMER_THROW, GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS}},
    {P("Mummy's Curse", "Poisonous on top: keep your feet off them.", "three Poison Pokeys", 4, 2, NJ), A_EKI, 9, 4, 3,
     {GC_ITEM_FIRE_DRIVE, GC_ITEM_POWER_PLUS}},
    {P("Spiky Fliers", "Spikes and wings: the partner gets them down.", "three Spiky Parabuzzies", 4, 3, 0), A_EKI,
     13, 4, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_HAMMER_THROW}},
    {P("Train Cloud", "The hands guard it; strike through them.", "Smorg", 4, 6, 0), A_RSH, 1, 4, 3,
     {GC_ITEM_POWER_SMASH, GC_ITEM_FIRE_DRIVE, GC_ITEM_POWER_PLUS, GC_ITEM_CHARGE},
     {GC_ITEM_THUNDER_RAGE, GC_ITEM_ULTRA_SHROOM, GC_ITEM_JAMMIN_JELLY}},
    {P("Frozen Garden", "Biting plants like heat even less than cold.", "four Frost Piranhas", 4, 2, 0), A_BOM, 6, 4, 3,
     {GC_ITEM_FIRE_DRIVE, GC_ITEM_QUAKE_HAMMER}, {GC_ITEM_FIRE_FLOWER}},
    {P("Big Guns", "The cannons fire Bombshell Bills; take the cannons out.", "two Bombshell Bill Blasters", 4, 3, 0),
     A_LAS, 25, 4, 3, {GC_ITEM_PIERCING_BLOW, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {GC_ITEM_THUNDER_RAGE}},
    /* 5: chapters 7-8 */
    {P("Moon Rocks", "Defence 5: only piercing hits get through.", "three Moon Clefts", 5, 3, 0), A_MOO, 14, 4, 3,
     {GC_ITEM_PIERCING_BLOW, GC_ITEM_HEAD_RATTLE}, {GC_ITEM_THUNDER_RAGE}},
    {P("Z-Barrier", "Break the shield-makers first.", "two Z-Yuxes", 5, 3, 0), A_MOO, 6, 4, 5,
     {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}},
    {P("Elite Squad", "Four of the best: a Star Power evens it.", "four Elite X-Nauts", 5, 2, 0), A_AJI, 12, 4, 3,
     {GC_ITEM_QUAKE_HAMMER, GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}, {GC_ITEM_EARTH_QUAKE}},
    {P("Mad Scientists", "They buff each other; don't give them the time.", "four X-Naut PhDs", 5, 3, 0), A_AJI, 20, 4,
     6, {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {GC_ITEM_THUNDER_RAGE}},
    {P("Grapple 2.0", "Its fists come back; its head doesn't.", "Magnus von Grapple 2.0", 5, 6, 0), A_AJI, 5, 4, 3,
     {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_BOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_CHARGE, GC_ITEM_DEFEND_PLUS},
     {GC_ITEM_THUNDER_RAGE, GC_ITEM_ULTRA_SHROOM, GC_ITEM_JAMMIN_JELLY}},
    {P("Hyper Hype", "They charge up; hit them before they let go.", "three Hyper Goombas", 5, 1, ND), A_GRA, 4, 4, 4,
     {GC_ITEM_POWER_BOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}},
    {P("Hyper Spikes", "Charged and spiked.", "three Hyper Spiky Goombas", 5, 2, NJ), A_GRA, 6, 4, 2,
     {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}},
    {P("Haunted Hall", "Dark Boos vanish: hit them while you see them.", "four Dark Boos", 5, 2, 0), A_PIK, 9, 5, 1,
     {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS}, {GC_ITEM_EARTH_QUAKE}},
    {P("Phantom Fire", "Fire can't hurt them: ice can.", "three Phantom Embers", 5, 2, 0), A_LAS, 55, 5, 4,
     {GC_ITEM_ICE_SMASH, GC_ITEM_MULTIBOUNCE}, {GC_ITEM_ICE_STORM}},
    {P("Chain Gang", "Defence 5 and big teeth.", "three Chain Chomps", 5, 3, 0), A_LAS, 43, 5, 3,
     {GC_ITEM_PIERCING_BLOW, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {GC_ITEM_THUNDER_RAGE}},
    {P("Night Flight", "They drain what they bite: don't let them.", "four Swoopulas", 5, 2, ND), A_LAS, 20, 5, 5,
     {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_DAMAGE_DODGE}, {GC_ITEM_EARTH_QUAKE}},
    {P("Gloom and Doom", "Its breath is the danger: guard it, then strike.", "Gloomtail", 5, 8, 0), A_LAS, 14, 5, 4,
     {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_BOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS, GC_ITEM_DEFEND_PLUS, GC_ITEM_FEELING_FINE},
     {GC_ITEM_ULTRA_SHROOM, GC_ITEM_ULTRA_SHROOM, GC_ITEM_JAMMIN_JELLY, GC_ITEM_THUNDER_RAGE}},
    {P("Queen's Gambit", "Hold on through her first form; the real fight starts after.", "the Shadow Queen", 5, 12,
       0), A_LAS, 16, 5, 2,
     {GC_ITEM_POWER_SMASH, GC_ITEM_POWER_BOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS, GC_ITEM_DEFEND_PLUS, GC_ITEM_FEELING_FINE},
     {GC_ITEM_ULTRA_SHROOM, GC_ITEM_ULTRA_SHROOM, GC_ITEM_JAMMIN_JELLY, GC_ITEM_JAMMIN_JELLY, GC_ITEM_LIFE_SHROOM}},
    /* --- Lethal: everything down this turn, on the FP given --- */
    {V("Clean Sweep", "Two moves that hit every Fuzzy: who pays for which?",
       "Five FP is exactly enough for both of them.", "four Fuzzies", 1, LETHAL, WIN, 0, NULL, 1, 1, NI, 0, 1),
     A_HEI, 22, 2, 2, {GC_ITEM_MULTIBOUNCE}, {0}, .fp = 5, .master = {.hp = 1, .flags = ND}},
    {V("Wishbone", "The red one is the only one that matters, and the shell can't reach the rest.",
       "One swing for the floor, one shell for the leader.", "Red Bones and four Dull Bones", 2, LETHAL, WIN, 0,
       NULL, 1, 1, NI, 0, 1),
     A_GON, 6, 2, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS}, {0}, .fp = 3, .master = {.hp = 1, .flags = ND}},
    {V("Hyper Drive", "They spend their first turn charging up: that is the only turn you can spare.",
       "Four FP, eight HP each: count what one move does to all three.", "three Hyper Goombas", 3, LETHAL,
       WIN, 0, NULL, 2, 2, NI, 0, 1),
     A_GRA, 4, 4, 0, {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .hp = 10, .fp = 4, .master = {.hp = 1, .flags = ND}},
    /* --- Hold the Line: survive, keep the partner up, Superguard --- */
    {V("Last Stand", "You can't beat it: you only need to be standing.", "Every guarded hit loses a point.",
       "Blooper", 2, HOLD, SURVIVE, 0, NULL, 3, 3, 0, 0, 1),
     A_TIK, 3, 1, 0, {0}, {0}, .hp = 3, .master = {.hp = 1, .superguards = 2}},
    {V("Perfect Parry", "One HP, and they hit for eight. A guard won't do.",
       "Press B just as the blow lands.", "three Hyper Goombas", 3, HOLD, SURVIVE, 0, NULL, 3, 3, 0, 2, 1),
     A_GRA, 4, 4, 0, {0}, {0}, .hp = 1, .master = {.maxTurns = 4, .superguards = 3}},
    {V("Bodyguard", "Goombella has one HP left: don't give them a turn to use it.",
       "Each X-Naut has four HP; each of you does two a stomp.", "two X-Nauts", 3, HOLD, PARTNER, 0, NULL, 1, 1, 0,
       0, 1),
     A_MRI, 6, 2, 1, {0}, {0}, .partnerHp = 1, .master = {.hp = 1, .flags = ND}},
    /* --- Crowd Pleaser: Star Power from the audience --- */
    {V("Showtime", "The crowd pays for a show, not for a quick win.", "Tactics has a way to play to them.",
       "a Goomba", 2, CROWD, SP, 50, NULL, 4, 4, 0, 0, 1),
     A_TIK, 14, 1, 0, {0}, {0}, .sp = -1, .master = {.hp = 1, .flags = ND}},
    /* --- Hit List: the order of knock-outs, the finisher --- */
    {V("Head of the Table", "The red one rebuilds the others: they have to be gone before he is.",
       "One bounce across the whole table first, then the red one.", "Red Bones and four Dull Bones", 3,
       HITLIST, LAST, GC_UNIT_RED_BONES, "Red Bones", 2, 2, NI, 0, 1),
     A_GON, 6, 2, 1, {GC_ITEM_POWER_PLUS, GC_ITEM_MULTIBOUNCE}, {0}, .fp = 2, .master = {.flags = ND}},
    {V("Finishing Touch", "Save the bolt for the last one standing.", "The Goomba goes down to anything; the Koopa doesn't.",
       "a Koopa Troopa and a Goomba", 2, HITLIST, FINISHER, PORT_PUZZLE_ACT_ITEM, NULL, 2, 2, 0, 0, 1),
     A_HEI, 6, 1, 1, {0}, {GC_ITEM_THUNDER_BOLT}, .master = {.flags = ND}},
    /* --- Odd Tools: status only, items only, no action commands --- */
    {V("Pocket Change", "No jump, no hammer, no partner: what's in the bag?", "The red one puts the others back together: leave nothing standing to do it.",
       "Red Bones and four Dull Bones", 2, ODD, ITEMS, 0, NULL, 2, 2, NJ | NH | NS, 0, 1),
     A_GON, 6, 1, 0, {0}, {GC_ITEM_MUSHROOM, GC_ITEM_THUNDER_BOLT, GC_ITEM_FIRE_FLOWER, GC_ITEM_POWER_PUNCH, GC_ITEM_THUNDER_RAGE}, .master = {.flags = ND}},
    {V("Hands Off", "No timed presses: every attack lands once, for its plain damage.",
       "Two of you, two turns, two X-Nauts of four HP.", "two X-Nauts", 3, ODD, NO_AC, 0, NULL, 2, 2, NI, 0, 1),
     A_MRI, 6, 2, 1, {0}, {0}, .master = {.hp = 7}},
    /* --- Gauntlet: waves, HP and FP carried over --- */
    {V("Bone Yard", "Two fights, six FP, two turns.", "The same swing clears the small ones in both.",
       "Dull Bones, then Red Bones and Dull Bones", 3, GAUNTLET, WIN, 0, NULL, 2, 2, NI, 0, 1),
     A_GON, 7, 2, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS}, {0}, .wave2 = 6 + 1, .fp = 6, .master = {.flags = ND}},
    /* --- (0.6.0, the second set: 64 on) --- */
    /* Lethal */
    {V("Overdrive", "They spend their first turn charging: there is no second one.",
       "Mario's bounce leaves each at half. What hits all three from the partner's side?", "three Hyper Goombas", 4,
       LETHAL, WIN, 0, NULL, 1, 1, NI, 0, 1),
     A_GRA, 4, 4, 2, {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .fp = 5, .master = {.hp = 1, .flags = ND}},
    {V("Last Call", "Spikes on every head: nothing from above.", "The ground shakes for all three; the shell rolls under all three.",
       "three Hyper Spiky Goombas", 5, LETHAL, WIN, 0, NULL, 1, 1, NI | NJ, 0, 1),
     A_GRA, 6, 4, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .fp = 6, .master = {.hp = 1, .flags = ND}},
    {V("Weed Whacker", "Four plants, one turn, and a hammer that shakes the ground.",
       "The quake leaves them at one HP: the shell does the rest.", "four Pale Piranhas", 4, LETHAL, WIN, 0, NULL, 1, 1,
       NI | NJ, 0, 1),
     A_MRI, 10, 2, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS}, {0}, .fp = 6, .master = {.hp = 1, .flags = ND}},
    /* Hold the Line */
    {V("Stand Firm", "You don't have to win: just be standing in two turns.", "A press of A as the blow lands takes a point off.",
       "a Goomba", 1, HOLD, SURVIVE, 0, NULL, 2, 2, 0, 0, 1),
     A_TIK, 14, 0, 0, {0}, {0}, .hp = 3, .master = {.hp = 1, .superguards = 1}},
    {V("Unbroken", "One HP for four turns of eight-damage hits.", "Every hit has to be met with B, right as it lands.",
       "three Hyper Goombas", 4, HOLD, SURVIVE, 0, NULL, 4, 4, 0, 3, 1),
     A_GRA, 4, 4, 0, {0}, {0}, .hp = 1, .master = {.maxTurns = 5, .superguards = 4}},
    {V("Fortress", "Spiked and charged, and you on one HP.", "Superguards hit back: a point each, and they add up.",
       "three Hyper Spiky Goombas", 5, HOLD, SURVIVE, 0, NULL, 4, 4, 0, 4, 1),
     A_GRA, 6, 4, 0, {0}, {0}, .hp = 1, .master = {.maxTurns = 5, .superguards = 5}},
    /* Crowd Pleaser */
    {V("Warm-Up Act", "Before the Goomba goes down, give them something to watch.", "Appeal is under Tactics.",
       "a Goomba", 1, CROWD, SP, 10, NULL, 3, 3, 0, 0, 1),
     A_TIK, 14, 1, 0, {0}, {0}, .sp = -1, .master = {.flags = ND}},
    {V("Encore", "Two of you can play to the crowd, and timed hits please it too.",
       "Appeal twice, then win with good timing.", "two X-Nauts", 3, CROWD, SP, 20, NULL, 3, 2, 0, 0, 1),
     A_MRI, 6, 2, 1, {0}, {0}, .sp = -1, .master = {.maxTurns = 2}},
    {V("Standing Ovation", "They charge for a turn: the crowd likes a show while they do.",
       "Their charged hit pays the crowd too, if you Superguard it.", "three Hyper Goombas", 4, CROWD, SP, 30, NULL,
       3, 2, 0, 0, 1),
     A_GRA, 4, 4, 2, {GC_ITEM_MULTIBOUNCE, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .sp = -1, .master = {.maxTurns = 2}},
    {V("Curtain Call", "The bones fall fast; the crowd wants a longer show.", "Appeal first, then one sweep each turn.",
       "Red Bones and four Dull Bones", 5, CROWD, SP, 40, NULL, 3, 2, NI, 0, 1),
     A_GON, 6, 2, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS}, {0}, .sp = -1, .master = {.maxTurns = 2}},
    {V("Matinee", "Four small Fuzzies make a long show if you let them.", "Appeal, both of you, then bounce across them.",
       "four Fuzzies", 4, CROWD, SP, 20, NULL, 3, 2, NI, 0, 1),
     A_HEI, 22, 2, 2, {GC_ITEM_MULTIBOUNCE}, {0}, .sp = -1, .master = {.maxTurns = 2}},
    /* Hit List */
    {V("Partner's Credit", "The last blow is Goombella's to land.", "Mario can do something else this turn.", "a Goomba",
       1, HITLIST, FINISHER, PORT_PUZZLE_ACT_PARTNER, NULL, 1, 1, 0, 0, 1),
     A_TIK, 14, 1, 1, {0}, {0}, .master = {.hp = 1, .flags = ND}},
    {V("Shell First", "The Koopa goes down before the Goomba does.",
       "The ground-shaker takes the Goomba too: pick the move that hits only the Koopa, through its shell.",
       "a Koopa Troopa and a Goomba", 3, HITLIST, FIRST, GC_UNIT_KOOPA_TROOPA, "the Koopa Troopa", 1, 1, NI, 0, 1),
     A_HEI, 6, 2, 1, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_JUMP, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .fp = 3, .master = {.hp = 1, .flags = ND}},
    {V("Grand Finale", "The crowd wants the last ones down by a Star Power.", "Leave them all low first, then shake the stage.",
       "four Fuzzies", 5, HITLIST, FINISHER, PORT_PUZZLE_ACT_SPECIAL, NULL, 2, 2, NI, 0, 1),
     A_HEI, 22, 2, 1, {GC_ITEM_MULTIBOUNCE}, {0}, .master = {.fp = 2}},
    {V("Hammer Time", "The last ones go down to the hammer.", "Leave them all low first, then shake the floor.",
       "four Fuzzies", 4, HITLIST, FINISHER, PORT_PUZZLE_ACT_HAMMER, NULL, 2, 2, NI, 0, 1),
     A_HEI, 22, 2, 1, {GC_ITEM_MULTIBOUNCE, GC_ITEM_QUAKE_HAMMER}, {0}, .master = {.fp = 5}},
    /* Odd Tools: no direct hits (Superguards hit back), items only, no action commands */
    {V("Return to Sender", "You may not hit it: let it come to you.", "A Superguard hits back for one.", "a Goomba", 1,
       ODD, STATUS, 0, NULL, 2, 2, NI, 0, 1),
     A_TIK, 14, 0, 0, {0}, {0}, .master = {.hp = 1}},
    {V("Thin Skin", "No hitting, and one HP.", "Every blow it throws must come back to it.", "a Spinia", 3, ODD,
       STATUS, 0, NULL, 3, 3, NI, 0, 1),
     A_TIK, 6, 0, 0, {0}, {0}, .hp = 1, .master = {.flags = ND}},
    {V("Live Wire", "Two spiked Goombas, one HP, and you may not touch them.",
       "Each Superguard is a point back: they have two each.", "two Spiky Goombas", 4, ODD, STATUS, 0, NULL, 4, 4,
       NI, 0, 1),
     A_TIK, 5, 0, 0, {0}, {0}, .hp = 1, .master = {.superguards = 4}},
    {V("Bag of Tricks", "They hit for eight once they've charged: one turn, and only the bag.",
       "Five to all from one, three to all from the other: two hands, two items.", "three Hyper Goombas", 5, ODD,
       ITEMS, 0, NULL, 1, 1, NJ | NH | NS, 0, 1),
     A_GRA, 4, 4, 1, {0}, {GC_ITEM_MUSHROOM, GC_ITEM_THUNDER_BOLT, GC_ITEM_THUNDER_RAGE, GC_ITEM_FIRE_FLOWER, GC_ITEM_POW_BLOCK}, .master = {.hp = 1, .flags = ND}},
    {V("Silent Running", "No timed presses: every stomp lands once, for its plain damage.",
       "Four of them, two of you, two turns: one each, each time.", "four Dull Bones", 4, ODD, NO_AC, 0, NULL, 2, 2,
       NI, 0, 1),
     A_GON, 7, 2, 1, {0}, {0}, .master = {.hp = 5}},
    /* Gauntlet */
    {V("Double Feature", "Two fights, two turns: one blow each.", "The second one has spikes.",
       "a Goomba, then a Spiky Goomba", 1, GAUNTLET, WIN, 0, NULL, 2, 2, NI, 0, 1),
     A_TIK, 14, 0, 0, {0}, {0}, .wave2 = 16 + 1, .master = {.hp = 1, .flags = ND}},
    {V("Air and Ground", "Wings first, then spikes.", "The shell only reaches the front one.",
       "a Paragoomba, then two Spiky Goombas", 2, GAUNTLET, WIN, 0, NULL, 2, 2, NI, 0, 1),
     A_TIK, 15, 1, 2, {0}, {0}, .wave2 = 5 + 1, .master = {.hp = 1, .flags = ND}},
    {V("Graveyard Shift", "Three fights, nine FP, three turns.", "Each fight is one swing, and one shell for the leader.",
       "Dull Bones, Red Bones and Dull Bones, Dull Bones again", 4, GAUNTLET, WIN, 0, NULL, 3, 3, NI, 0, 1),
     A_GON, 7, 2, 2, {GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS}, {0}, .wave2 = 6 + 1, .wave3 = 7 + 1, .fp = 9, .master = {.flags = ND}},
    {V("Marathon", "Three fights, three turns, and the FP has to last all of them.",
       "The quake for the spikes, a bounce for the plain ones, the shell every time.",
       "three Hyper Spiky Goombas, then three Hyper Goombas twice", 5, GAUNTLET, WIN, 0, NULL, 3, 3, NI, 0, 1),
     A_GRA, 6, 4, 2, {GC_ITEM_MULTIBOUNCE, GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .wave2 = 4 + 1,
     .wave3 = 4 + 1, .fp = 16, .master = {.hp = 1, .flags = ND}},
    {V("Night Shift", "Spiked first, then plain: the shell rolls under both.", "The quake for the spikes, the bounce for the rest.",
       "three Hyper Spiky Goombas, then three Hyper Goombas", 4, GAUNTLET, WIN, 0, NULL, 2, 2, NI, 0, 1),
     A_GRA, 6, 4, 2, {GC_ITEM_MULTIBOUNCE, GC_ITEM_QUAKE_HAMMER, GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS}, {0}, .wave2 = 4 + 1,
     .fp = 11, .master = {.hp = 1, .flags = ND}},
};

#define PUZZLE_COUNT PORT_PZ_COUNT
_Static_assert(sizeof(gPortPzPuzzles) / sizeof(gPortPzPuzzles[0]) == PORT_PZ_COUNT, "the count puzzle_list.h says");
_Static_assert(PUZZLE_COUNT < PZ_MADE, "the made battle's slot is past the puzzles'");

PortPuzzle gPortPzMade;
int gPortPzMadeOn;
char gPortPzMadeName[PORT_MADE_NAME];
static char sMadeFoes[200];

const PortPuzzle* portPuzzleAt(int i) {
    return i == PZ_MADE ? &gPortPzMade : &gPortPzPuzzles[i];
}

PortPuzzleInfo gPortPzInfo[PZ_MAX]; /* the info with par and waves filled; the Masters' */
static PortPuzzleInfo sMasterInfo[PZ_MAX];
static int sInfoMade;
void (*gPortPzTune)(PortPuzzleInfo* info, int puzzle);

void portPuzzleMakeInfo(void) {
    int i;
    if (sInfoMade) {
        return;
    }
    sInfoMade = 1;
    for (i = 0; i < PUZZLE_COUNT; i++) {
        const PortPuzzle* z = &gPortPzPuzzles[i];
        PortPuzzleInfo* p = &gPortPzInfo[i];
        PortPuzzleInfo* m = &sMasterInfo[i];
        *p = z->info;
        if (gPortPzTune != NULL) {
            gPortPzTune(p, i);
        }
        p->waves = 1 + (z->wave2 != 0) + (z->wave3 != 0);
        if (p->par <= 0) {
            p->par = p->maxTurns; /* (the tutorial: its limit) */
        }
        *m = *p;
        if (p->hasMaster) {
            m->maxTurns = z->master.maxTurns > 0 ? z->master.maxTurns : p->maxTurns;
            m->flags |= z->master.flags;
            m->goalArg = z->master.goalArg != 0 ? z->master.goalArg : p->goalArg;
            m->superguards = z->master.superguards != 0 ? z->master.superguards : p->superguards;
            m->par = m->maxTurns < p->par ? m->maxTurns : p->par;
            m->difficulty = p->difficulty < 5 ? p->difficulty + 1 : 5;
            m->hasMaster = 0;
        }
    }
}

/* the one being played (-1 none), today's, its turn, its Master variant; the wave fought (0 the first), the turns before
   it; the goal's records so far */
int gPortPzActive = -1, gPortPzDaily, gPortPzTurn, gPortPzMaster;
int gPortPzWave, gPortPzTurnBase, gPortPzSpGained, gPortPzSuperguards;

int gPortPzBest[PZ_MAX];       /* fewest turns solved in (0: never) */
int gPortPzMasterBest[PZ_MAX]; /* the same for the Master variant */
static int sBestRead;
int gPortPzStartAsk = -1, gPortPzStartDaily, gPortPzStartMaster, gPortPzStopAsk; /* __atomic: the page's thread */

int portPuzzleCount(void) {
    return PUZZLE_COUNT;
}

const PortPuzzleInfo* portPuzzleInfo(int i) {
    portPuzzleMakeInfo();
    if (i == PZ_MADE) {
        return gPortPzMadeOn ? &gPortPzInfo[PZ_MADE] : NULL;
    }
    return i >= 0 && i < PUZZLE_COUNT ? &gPortPzInfo[i] : NULL;
}

const PortPuzzleInfo* portPuzzleMasterInfo(int i) {
    portPuzzleMakeInfo();
    return i >= 0 && i < PUZZLE_COUNT && gPortPzInfo[i].hasMaster ? &sMasterInfo[i] : NULL;
}

/* the one being played's goal (the Master's when it's that) */
const PortPuzzleInfo* portPuzzleActiveInfo(void) {
    return gPortPzActive < 0 ? NULL : gPortPzMaster ? portPuzzleMasterInfo(gPortPzActive) : portPuzzleInfo(gPortPzActive);
}

static const char* const kTrackNames[PORT_PUZZLE_TRACK_COUNT] = {
    "Tutorial", "Lethal", "Hold the Line", "Crowd Pleaser", "Hit List", "Odd Tools", "Gauntlet",
};

const char* portPuzzleTrackName(int track) {
    return track >= 0 && track < PORT_PUZZLE_TRACK_COUNT ? kTrackNames[track] : "";
}

int portPuzzleTrackList(int track, int* out, int max) {
    int i, n = 0;
    for (i = 0; i < PUZZLE_COUNT; i++) {
        if (gPortPzPuzzles[i].info.track == track && n < max) {
            out[n++] = i;
        }
    }
    return n;
}

/* the lockstep clock's day (date_seed.h): the page's, the battle's and a replay's agree */
unsigned portPuzzleDay(void) {
    return portDateDay();
}

/* Today's: from the later tracks (never a tutorial lesson), by the UTC weekday's difficulty: Monday and Tuesday
   the gentle ones, the middle of the week 3, Friday 4, the weekend the hardest */
int portPuzzleDaily(void) {
    static const unsigned char kLow[7] = {1, 2, 3, 3, 4, 5, 4}, kHigh[7] = {2, 2, 3, 3, 4, 5, 5}; /* Monday first */
    const unsigned day = portPuzzleDay();
    const int weekday = (int)((day + 3u) % 7u); /* (1970-01-01, day 0, was a Thursday) */
    int pool[PZ_MAX], n = 0, i;
    unsigned x = day * 2654435761u;
    portPuzzleMakeInfo();
    for (i = 0; i < PUZZLE_COUNT; i++) {
        if (gPortPzInfo[i].track != PORT_PUZZLE_TRACK_TUTORIAL && gPortPzInfo[i].difficulty >= kLow[weekday] &&
            gPortPzInfo[i].difficulty <= kHigh[weekday]) {
            pool[n++] = i;
        }
    }
    if (n == 0) {
        for (i = 0; i < PUZZLE_COUNT; i++) {
            if (gPortPzInfo[i].track != PORT_PUZZLE_TRACK_TUTORIAL) {
                pool[n++] = i;
            }
        }
    }
    x ^= x >> 15;
    return n > 0 ? pool[x % (unsigned)n] : 0;
}

static void resultsPath(char* out, size_t size) {
    snprintf(out, size, "%s/puzzles.txt", portSettingsUserPath());
}

static void writeBest(void);

/* (again: it couldn't be read before, and what was solved meanwhile stands beside it: the fewer turns of each) */
static void readBest(void) {
    char path[1024];
    int again;
    FILE* f;
    if (sBestRead) {
        return;
    }
    sBestRead = 1;
    resultsPath(path, sizeof(path));
    again = portKeptHeld(path);
    if ((f = portKeptOpen(path, "r", &sBestRead)) != NULL) {
        int n, t, m;
        char line[64];
        while (fgets(line, sizeof(line), f) != NULL) {
            const int got = sscanf(line, "%d %d %d", &n, &t, &m);
            if (got >= 2 && n >= 1 && n <= PUZZLE_COUNT) {
                t = t > 0 ? t : 0;
                m = got == 3 && m > 0 ? m : 0;
                gPortPzBest[n - 1] = gPortPzBest[n - 1] == 0 || (t != 0 && t < gPortPzBest[n - 1]) ? t : gPortPzBest[n - 1];
                gPortPzMasterBest[n - 1] = gPortPzMasterBest[n - 1] == 0 || (m != 0 && m < gPortPzMasterBest[n - 1]) ? m : gPortPzMasterBest[n - 1];
            }
        }
        fclose(f);
        if (again) {
            writeBest();
        }
    }
}

static void writeBest(void) {
    char path[1024];
    FILE* f;
    int i;
    resultsPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) != NULL) {
        fprintf(f, "# Paper Cut battle puzzles solved: number, fewest turns, the Master variant's fewest\n");
        for (i = 0; i < PUZZLE_COUNT; i++) {
            if (gPortPzMasterBest[i] > 0) {
                fprintf(f, "%d %d %d\n", i + 1, gPortPzBest[i], gPortPzMasterBest[i]);
            } else if (gPortPzBest[i] > 0) {
                fprintf(f, "%d %d\n", i + 1, gPortPzBest[i]);
            }
        }
        portFileWriteClose(f, path);
    }
}

void portPuzzleKeepBest(int i, int master, int turns) {
    int* best = master ? gPortPzMasterBest : gPortPzBest;
    readBest();
    if (best[i] == 0 || turns < best[i]) {
        best[i] = turns;
        if (master && gPortPzBest[i] == 0) {
            gPortPzBest[i] = turns; /* (the Master solved: the puzzle too) */
        }
        writeBest();
    }
}

int portPuzzleSolved(int i, int* bestTurns) {
    readBest();
    if (i < 0 || i >= PUZZLE_COUNT) {
        return 0;
    }
    if (bestTurns != NULL) {
        *bestTurns = gPortPzBest[i];
    }
    return gPortPzBest[i] > 0;
}

int portPuzzleMasterSolved(int i, int* bestTurns) {
    readBest();
    if (i < 0 || i >= PUZZLE_COUNT) {
        return 0;
    }
    if (bestTurns != NULL) {
        *bestTurns = gPortPzMasterBest[i];
    }
    return gPortPzMasterBest[i] > 0;
}

int portPuzzleStars(int i) {
    const PortPuzzleInfo* p = portPuzzleInfo(i);
    int best = 0;
    if (p == NULL || !portPuzzleSolved(i, &best)) {
        return 0;
    }
    if (best > p->par) {
        return 1;
    }
    return p->hasMaster && portPuzzleMasterSolved(i, NULL) ? 3 : 2;
}

int portPuzzleActive(int* daily, int* turn, int* maxTurns) {
    const PortPuzzleInfo* p = portPuzzleActiveInfo();
    if (daily != NULL) {
        *daily = gPortPzDaily;
    }
    if (turn != NULL) {
        *turn = gPortPzTurnBase + gPortPzTurn;
    }
    if (maxTurns != NULL) {
        *maxTurns = p != NULL ? p->maxTurns : 0;
    }
    return gPortPzActive;
}

int portPuzzleActiveMaster(void) {
    return gPortPzActive >= 0 && gPortPzMaster;
}

/* --- the goal as words --- */

static const char* const kActNames[PORT_PUZZLE_ACT_COUNT] = {"a jump", "the hammer", "an item", "a Star Power",
                                                             "the partner"};

int portPuzzleGoalText(const PortPuzzleInfo* p, const char* (*tr)(const char*), char* out, int size) {
    int n = 0;
#define PZ_ADD(...) (n += snprintf(out + n, (size_t)(size - n > 0 ? size - n : 0), __VA_ARGS__))
    if (p == NULL || size <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (p->goal == PORT_PUZZLE_GOAL_SURVIVE) {
        PZ_ADD(p->maxTurns == 1 ? tr("Hold out for 1 turn") : tr("Hold out for %d turns"), p->maxTurns);
    } else if (p->waves > 1) {
        PZ_ADD(tr("Win %d waves in %d turns"), p->waves, p->maxTurns);
    } else {
        PZ_ADD(p->maxTurns == 1 ? tr("Win in 1 turn") : tr("Win in %d turns"), p->maxTurns);
    }
    switch (p->goal) {
        case PORT_PUZZLE_GOAL_SP:
            PZ_ADD(tr(", earning %d.%d bars of Star Power"), p->goalArg / 100, (p->goalArg % 100) / 10);
            break;
        case PORT_PUZZLE_GOAL_PARTNER:
            PZ_ADD("%s", tr(", the partner never down"));
            break;
        case PORT_PUZZLE_GOAL_STATUS:
            PZ_ADD("%s", tr(", with no direct hits"));
            break;
        case PORT_PUZZLE_GOAL_ITEMS:
            PZ_ADD("%s", tr(", with items only"));
            break;
        case PORT_PUZZLE_GOAL_NO_AC:
            PZ_ADD("%s", tr(", with no action commands"));
            break;
        case PORT_PUZZLE_GOAL_FINISHER:
            PZ_ADD(tr(", the last knock-out by %s"),
                tr(kActNames[p->goalArg >= 0 && p->goalArg < PORT_PUZZLE_ACT_COUNT ? p->goalArg : 0]));
            break;
        case PORT_PUZZLE_GOAL_FIRST:
            PZ_ADD(tr(", %s down first"), tr(p->goalName != NULL ? p->goalName : ""));
            break;
        case PORT_PUZZLE_GOAL_LAST:
            PZ_ADD(tr(", %s down last"), tr(p->goalName != NULL ? p->goalName : ""));
            break;
        default:
            break;
    }
    if (p->superguards == 1) {
        PZ_ADD("%s", tr(", with a Superguard"));
    } else if (p->superguards > 1) {
        PZ_ADD(tr(", with %d Superguards"), p->superguards);
    }
    if (p->flags & PORT_PUZZLE_NO_ITEMS) {
        PZ_ADD("%s", tr(", without items"));
    }
    if (p->flags & PORT_PUZZLE_NO_DAMAGE) {
        PZ_ADD("%s", tr(", without being hurt"));
    }
    if (p->flags & PORT_PUZZLE_NO_JUMP) {
        PZ_ADD("%s", tr(", without jumping"));
    }
    if (p->flags & PORT_PUZZLE_NO_HAMMER) {
        PZ_ADD("%s", tr(", without the hammer"));
    }
    if (p->flags & PORT_PUZZLE_NO_SPECIAL) {
        PZ_ADD("%s", tr(", without Star Powers"));
    }
    PZ_ADD(".");
#undef PZ_ADD
    return n;
}

static const char* const kPartnerNames[8] = {"", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian",
                                              "Ms. Mowz"};

/* the set-up's numbers (the Master's when master) */
void portPuzzleSetupNumbers(const PortPuzzle* z, int master, int* hp, int* fp, int* sp) {
    const PortPuzzleTier* t = &gPortPzTiers[z->tier];
    *hp = z->hp > 0 ? z->hp : t->hp;
    *fp = z->fp > 0 ? z->fp : t->fp;
    *sp = z->sp > 0 ? z->sp : z->sp < 0 ? 0 : t->sp;
    if (master && z->info.hasMaster) {
        *hp = z->master.hp > 0 ? z->master.hp : *hp;
        *fp = z->master.fp > 0 ? z->master.fp : *fp;
        *sp = z->master.sp > 0 ? z->master.sp : z->master.sp < 0 ? 0 : *sp;
    }
}

int portPuzzleSetup(int i, int master, char* out, int size) {
    const PortPuzzle* z;
    int hp, fp, sp, n;
    if (i < 0 || i >= PUZZLE_COUNT || size <= 0) {
        return 0;
    }
    z = &gPortPzPuzzles[i];
    portPuzzleSetupNumbers(z, master, &hp, &fp, &sp);
    n = snprintf(out, (size_t)size, "Lv %d  HP %d  FP %d  SP %d.%d", gPortPzTiers[z->tier].level, hp, fp, sp / 100,
                 (sp % 100) / 10);
    if (z->partner > 0 && z->partner < 8 && n < size) {
        n += snprintf(out + n, (size_t)(size - n), "  + %s", kPartnerNames[(int)z->partner]);
    }
    return n;
}

int portPuzzleProgress(const char* (*tr)(const char*), char* out, int size) {
    const PortPuzzleInfo* p = portPuzzleActiveInfo();
    int n = 0;
    if (size <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (p == NULL) {
        return 0;
    }
    if (p->waves > 1) {
        n += snprintf(out + n, (size_t)(size - n), tr("Wave %d of %d"), gPortPzWave + 1, p->waves);
    }
    if (p->goal == PORT_PUZZLE_GOAL_SP && n < size) {
        n += snprintf(out + n, (size_t)(size - n), tr("%sStar Power %d.%d of %d.%d"), n > 0 ? "  " : "",
                      gPortPzSpGained / 100, (gPortPzSpGained % 100) / 10, p->goalArg / 100, (p->goalArg % 100) / 10);
    }
    if (p->superguards > 0 && n < size) {
        n += snprintf(out + n, (size_t)(size - n), tr("%sSuperguards %d of %d"), n > 0 ? "  " : "", gPortPzSuperguards,
                      p->superguards);
    }
    return n;
}

int portPuzzleStartAsk(int i, int daily, int master, const char** why);

int portPuzzleStartAsk(int i, int daily, int master, const char** why) {
    if ((i < 0 || i >= PUZZLE_COUNT) && !(i == PZ_MADE && gPortPzMadeOn && !master)) {
        *why = "No such puzzle.";
        return 0;
    }
    if (master && portPuzzleStars(i) < 2) {
        *why = "Solve it at par first.";
        if (getenv("TTYD_PUZZLE_SOLVE") == NULL) { /* (tests prove the Masters without the unlock) */
            return 0;
        }
    }
    if (portReplayActive()) {
        /* a start is no input: a playback would never go (online the Start menu's form starts it in every
         * game in the same frame; the settings page doesn't offer it then) */
        *why = "Not during a replay.";
        return 0;
    }
    {
        const char* refusal = portPuzzleStartRefusal(); /* (no file in play, a battle, another mode, the story) */
        if (refusal != NULL) {
            *why = refusal;
            return 0;
        }
    }
    __atomic_store_n(&gPortPzStartDaily, daily, __ATOMIC_SEQ_CST);
    __atomic_store_n(&gPortPzStartMaster, master, __ATOMIC_SEQ_CST);
    __atomic_store_n(&gPortPzStartAsk, i, __ATOMIC_SEQ_CST);
    return 1;
}

int portPuzzleStart(int i, int daily, const char** why) {
    return portPuzzleStartAsk(i, daily, 0, why);
}

int portPuzzleStartMaster(int i, const char** why) {
    if (portPuzzleMasterInfo(i) == NULL) {
        *why = "This one has no Master variant.";
        return 0;
    }
    return portPuzzleStartAsk(i, 0, 1, why);
}

void portPuzzleGiveUp(void) {
    __atomic_store_n(&gPortPzStopAsk, 1, __ATOMIC_SEQ_CST);
}

/* --- the battle maker's battle (port/include/port/battle_maker.h) --- */

int portPuzzleMadeIndex(void) {
    return PZ_MADE;
}

int portPuzzleAreaCount(void) {
    return A_COUNT;
}

const char* portPuzzleAreaFiles(int area) {
    return area >= 0 && area < A_COUNT ? gPortPzAreas[area].files : NULL;
}

int portPuzzleStartMade(const PortMadeBattle* b, const char** why) {
    PortPuzzle* z = &gPortPzMade;
    PortPuzzleInfo* p = &gPortPzInfo[PZ_MADE];
    static PortPuzzle sWas;
    static PortPuzzleInfo sWasInfo;
    static char sWasName[sizeof(gPortPzMadeName)], sWasFoes[sizeof(sMadeFoes)];
    const int wasOn = gPortPzMadeOn;
    int i, n = 0;
    if (b == NULL || b->area < 0 || b->area >= A_COUNT || b->tier < 0 ||
        b->tier >= (int)(PORT_PZ_TIERS)) {
        *why = "That battle can't be played.";
        return 0;
    }
    if (gPortPzActive >= 0 || __atomic_load_n(&gPortPzStartAsk, __ATOMIC_SEQ_CST) >= 0) {
        *why = "A puzzle is being played.";
        return 0;
    }
    portPuzzleMakeInfo();
    /* (the one before, put back if the start is refused: the results screen's Retry plays it) */
    sWas = gPortPzMade;
    sWasInfo = *p;
    memcpy(sWasName, gPortPzMadeName, sizeof(sWasName));
    memcpy(sWasFoes, sMadeFoes, sizeof(sWasFoes));
    snprintf(gPortPzMadeName, sizeof(gPortPzMadeName), "%s", b->name[0] != '\0' ? b->name : "My battle");
    sMadeFoes[0] = '\0';
    for (i = 0; i < b->foeCount && i < PORT_MADE_FOES; i++) {
        char name[64];
        const char* shown = b->hasVariant[i] && b->variants[i].name[0] != '\0'
                                ? b->variants[i].name
                                : portMadeFoeName(b->foes[i], name, sizeof(name));
        n += snprintf(sMadeFoes + n, n < (int)sizeof(sMadeFoes) ? sizeof(sMadeFoes) - (size_t)n : 0, "%s%s",
                      i > 0 ? ", " : "", shown);
        if (n >= (int)sizeof(sMadeFoes)) {
            break;
        }
    }
    memset(z, 0, sizeof(*z));
    z->info.name = gPortPzMadeName;
    z->info.hint = "";
    z->info.foes = sMadeFoes;
    z->info.difficulty = 1;
    z->info.maxTurns = b->maxTurns;
    z->info.flags = b->rules;
    z->info.track = PORT_PUZZLE_TRACK_TUTORIAL;
    z->info.goal = b->goal;
    z->info.par = b->maxTurns;
    z->info.waves = 1;
    z->area = (signed char)b->area;
    z->battle = (signed char)b->stage;
    z->tier = (signed char)b->tier;
    z->partner = (signed char)b->partner;
    for (i = 0; i < PZ_BADGES && i < PORT_MADE_BADGES; i++) {
        z->badges[i] = (short)b->badges[i];
    }
    for (i = 0; i < PZ_ITEMS && i < PORT_MADE_ITEMS; i++) {
        z->items[i] = (short)b->items[i];
    }
    *p = z->info;
    gPortPzMadeOn = 1;
    if (!portPuzzleStartAsk(PZ_MADE, 0, 0, why)) {
        gPortPzMade = sWas;
        *p = sWasInfo;
        memcpy(gPortPzMadeName, sWasName, sizeof(sWasName));
        memcpy(sMadeFoes, sWasFoes, sizeof(sWasFoes));
        gPortPzMadeOn = wasOn;
        return 0;
    }
    printf("[battle maker] %s asked: %s, stage %d, %s; tier %d, partner %d, goal %d in %d turns, rules %u\n",
           gPortPzMadeName, gPortPzAreas[b->area].map, b->stage, sMadeFoes, b->tier, b->partner, b->goal, b->maxTurns,
           b->rules);
    fflush(stdout);
    return 1;
}
