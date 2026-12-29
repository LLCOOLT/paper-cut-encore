// Sticker Star's bosses, written down for linked_fights.cpp: eight of its cast.
// Its fights are won with Things out of a sticker album, so each here is Paper Cut's own design (ss_bosses_aurora.c for the
// GameCube game says it at length): the same HP, attacks, defence, turns and lines, and their models' own animations with the
// frames at which they strike.
#include "linked_fights.h"
#include "wld/btl/constants.h"

namespace linked {
namespace fights {
namespace {

using namespace wld::btl;

// The first rows of every one of them.
enum { STAND, WALK, RUN, HURT, TALK, OWN };
#define ROWS "S_1|S_2", "W_1|W_2|S_1", "R_1|R_2|W_1|S_1", "D_1|S_1", "N_1|T_1|S_1"

const char* const GOOMBA_ANIMS[] = {ROWS, "T_1", "A_4B", "H_1", "A_4A"};
const char* const CROWNED_ANIMS[] = {"S_3|S_2|S_1", "W_2|W_1|S_2", "W_2|W_1|S_2", "D_3|D_1|S_3", "T_2|T_1", "T_1", "H_3|A_4B", "A_5B|A_5A|A_4A", "T_2|T_1", "H_3|A_4A", "F_1"};
const char* const POKEY_ANIMS[] = {ROWS, "A2_1", "A3_1@104>A3_2", "A2_2@86>A2_3", "D_1"};
const char* const POKEY_HEAD_ANIMS[] = {ROWS, "S_1", "A1_2", "A2_1", "A2_3"};
const char* const BLOOPER_ANIMS[] = {ROWS, "X_1", "A_1A@34>A_1C", "A_8A@90>A_8B", "A_8C", "A_3A", "A_3C", "A_4A", "A_4B_a"};
const char* const PETEY_ANIMS[] = {ROWS, "X_1", "A_3", "A_1a", "A_1b@12>A_1c", "A_1d", "A_4a", "A_4b"};
const char* const BLIZZARD_ANIMS[] = {ROWS, "A_1", "E_1", "X_1", "E_2"};
const char* const KAMEK_ANIMS[] = {ROWS, "A_1B@26>A_1C", "A_1D@34>A_1E", "A_1B", "A_2A@20>A_2C", "A_2B@22>A_2C", "A_3A", "A_3B@14>A_3C", "A_5C"};
const char* const JR_ANIMS[] = {ROWS, "X_1", "A_3F", "P_1A@38>P_1C", "A_14A", "A_14C", "A_9A|A_8A", "R_1|W_1", "A_4", "A_6A", "A_6C"};
const char* const BOWSER_ANIMS[] = {ROWS, "A_4A@20>A_4B", "A_4D", "A_1A", "A_1B", "A_1C", "A_3A", "A_3B", "A_3C", "X_1"};
const char* const GIANT_ANIMS[] = {ROWS, "A_5A", "A_5C@30>A_5D@20>A_5E@20>A_5F@20>A_5G", "A_1A@38>A_1B", "A_1C@20>A_1E", "A_1C@6>A_1D", "A_1E"};

// (a move's extras stand at the same place as the move below)
const MoveExtra GOOMBA_EXTRAS[BOSS_MOVES] = {{.hit = 52}, {.hit = 20, .prop = "e_kirakuribo"}, {.every = 3, .hit = 138}};
const MoveExtra CROWNED_EXTRAS[BOSS_MOVES] = {{.hit = 20}, {.hit = 10}, {.every = 3, .hit = 8}};
const MoveExtra POKEY_EXTRAS[BOSS_MOVES] = {{.hit = 104}, {.hit = 36, .prop = "e_sanbo_body"}, {.every = 3, .hit = 32}};
const MoveExtra POKEY_HEAD_EXTRAS[BOSS_MOVES] = {{.hit = 10}, {.every = 3, .hit = 6}};
const MoveExtra BLOOPER_EXTRAS[BOSS_MOVES] = {{.hit = 34}, {}, {.every = 3, .hit = 45}, {.from = 2}, {.isScattered = true}};
const MoveExtra PETEY_EXTRAS[BOSS_MOVES] = {{.hit = 14}, {.hit = 8}, {.every = 3, .hit = 30}, {.status = STATUS_TUYOTUYO, .statusPower = 2, .statusTurns = 3}, {.every = 3, .hit = 4}};
const MoveExtra BLIZZARD_EXTRAS[BOSS_MOVES] = {{.hit = 4, .prop = "e_slowman_tama"}, {.hit = 30}, {.every = 3, .hit = 4}, {}, {}, {.hit = 4}};
const MoveExtra KAMEK_EXTRAS[BOSS_MOVES] = {
    {.hit = 24}, {.hit = 8, .isScattered = true}, {.every = 4, .hit = 10}, {.hit = 14}, {.status = STATUS_DODGE, .statusPower = 1, .statusTurns = 2}, {.every = 3, .hit = 24}};
const MoveExtra JR_EXTRAS[BOSS_MOVES] = {
    {.hit = 54}, {.hit = 38}, {.every = 3, .hit = 14}, {.status = STATUS_HARD, .statusPower = 2, .statusTurns = 2}, {.hit = 24}, {.every = 3, .hit = 78}};
const MoveExtra BOWSER_EXTRAS[BOSS_MOVES] = {{.hit = 12}, {}, {.every = 3, .hit = 40}, {.every = 4, .attackDown = 2, .attackDownChance = 70}};
const MoveExtra GIANT_EXTRAS[BOSS_MOVES] = {{.hit = 60}, {.hit = 6, .prop = "e_dekakoopa_tama01"}, {.every = 3, .hit = 6}};

const char* const LINES_OF[][1] = {{"pc_ssb_ph0"}, {"pc_ssb_ph1"}, {"pc_ssb_ph2"}, {"pc_ssb_ph3"}, {"pc_ssb_ph4"}, {"pc_ssb_ph5"}, {"pc_ssb_ph6"}, {"pc_ssb_ph7"}};

enum Id { GOOMBA = 1, POKEY, BLOOPER, PETEY, BLIZZARD, KAMEK, JR, BOWSER, CROWNED, POKEY_HEAD, GIANT, COUNT = GIANT };

#define LOOK(file, rows) file, rows, static_cast<int>(sizeof(rows) / sizeof(*rows))
const Cast CASTS[COUNT] = {
    {LOOK("E_16KURIBO", GOOMBA_ANIMS), "Megasparkle Goomba", "pc_ssb_t0", LINES_OF[0], 1, GOOMBA_EXTRAS, 0, false, "STRM_BGM_BOSS_BATTLE_NORMAL"},
    {LOOK("e_dekasanbo_all", POKEY_ANIMS), "Tower Power Pokey", "pc_ssb_t1", LINES_OF[1], 1, POKEY_EXTRAS, 0, false, "STRM_BGM_BOSS_BATTLE_2_NORMAL"},
    {LOOK("e_deka_gesso_re", BLOOPER_ANIMS), "Gooper Blooper", "pc_ssb_t2", LINES_OF[2], 1, BLOOPER_EXTRAS, 0, false, "STRM_BGM_BOSS_BATTLE_3_NORMAL1", nullptr, 0, false, IM_SHOCK},
    {LOOK("e_boss_pakkun", PETEY_ANIMS), "Petey Piranha", "pc_ssb_t3", LINES_OF[3], 1, PETEY_EXTRAS, 0, false, "STRM_BGM_BOSS_BATTLE_5_NORMAL", nullptr, 0, false, IM_FIRE},
    {LOOK("e_slowman", BLIZZARD_ANIMS), "Mizzter Blizzard", "pc_ssb_t4", LINES_OF[4], 1, BLIZZARD_EXTRAS, 0, false, "STRM_BGM_BOSS_BATTLE4_NORMAL", nullptr, 0, false, IM_FIRE},
    {LOOK("e_kamek_b", KAMEK_ANIMS), "Kamek", "pc_ssb_t5", LINES_OF[5], 1, KAMEK_EXTRAS, 0, false, "STRM_BGM_KAMEK_BATTLE"},
    {LOOK("e_koopa_Jr", JR_ANIMS), "Bowser Jr.", "pc_ssb_t6", LINES_OF[6], 1, JR_EXTRAS, 0, false, "STRM_BGM_KOOPA_JR_BATTLE"},
    {LOOK("e_koopa", BOWSER_ANIMS), "Bowser", "pc_ssb_t7", LINES_OF[7], 1, BOWSER_EXTRAS, 0, false, "STRM_BGM_KOOPA_BATTLE"},
    // (E_16KURIBO_CROWN is the crown alone, a speck on the floor)
    {LOOK("E_16KURIBO", CROWNED_ANIMS), "Megasparkle Goomba", "pc_ssb_t0", LINES_OF[0], 1, CROWNED_EXTRAS, 0, true, nullptr},
    {LOOK("e_dekasanbo_head", POKEY_HEAD_ANIMS), "Tower Power Pokey", "pc_ssb_t1", LINES_OF[1], 1, POKEY_HEAD_EXTRAS, 0, true, nullptr},
    {LOOK("e_dekakoopa01", GIANT_ANIMS), "Bowser", "pc_ssb_t7", LINES_OF[7], 1, GIANT_EXTRAS, 0, true, nullptr},
};

// A move's row is its wind-up; `release`: what it lets go in. The heights are the most that they are drawn high.
#define BOSS(name, hp, defense, height, width) name, 0, 0, 0, -1, 1.0f, 0, hp, defense, width, height, STAND, WALK, RUN, HURT

const Pm64Boss UNITS[COUNT] = {
    {BOSS("Megasparkle Goomba", 70, 0, 85, 80),
     .moves = {{.kind = MV_RUSH, .power = 3, .row = OWN, .weight = 55, .release = OWN + 1, .windup = 10},
               {.kind = MV_SHOT, .power = 1, .row = OWN, .weight = 45, .release = OWN + 2, .windup = 10, .hits = 3},
               {.kind = MV_QUAKE, .power = 2, .row = OWN, .weight = 0, .status = ST_DIZZY, .statusTurns = 1, .statusChance = 30, .release = OWN + 3, .windup = 8, .pre = 1, .partner = 2}},
     .spawn1 = CROWNED, .fleeMsg = 1, .phaseAt = 50, .exit = EXIT_TRANSFORM, .talkRow = TALK},
    {BOSS("Tower Power Pokey", 75, 0, 85, 50),
     .moves = {{.kind = MV_RUSH, .power = 4, .row = OWN, .weight = 55, .release = OWN + 1, .windup = 5},
               {.kind = MV_SHOT, .power = 3, .row = OWN, .weight = 45, .release = OWN + 2, .windup = 5},
               {.kind = MV_QUAKE, .power = 2, .row = OWN, .weight = 0, .release = OWN + 2, .windup = 5, .pre = 1, .partner = 2}},
     .spawn1 = POKEY_HEAD, .fleeMsg = 1, .phaseAt = 50, .exit = EXIT_TRANSFORM, .hazard = HZ_SPIKE, .talkRow = TALK},
    {BOSS("Gooper Blooper", 80, 0, 85, 80),
     .moves = {{.kind = MV_RUSH, .power = 4, .row = OWN, .weight = 55, .release = OWN + 1, .windup = 10},
               {.kind = MV_SHOT, .power = 3, .row = OWN + 2, .weight = 45, .phase = 1, .status = ST_DIZZY, .statusTurns = 1, .statusChance = 30, .release = OWN + 3, .windup = 55},
               {.kind = MV_QUAKE, .power = 3, .row = OWN + 4, .weight = 0, .release = OWN + 4, .windup = 20, .pre = 1, .partner = 3, .post = OWN + 5},
               {.kind = MV_ALL, .power = 1, .row = OWN + 2, .weight = 0, .status = ST_POISON, .statusTurns = 3, .statusChance = 70, .release = OWN + 3, .windup = 55, .pre = 1, .partner = 1, .cooldown = 3},
               {.kind = MV_SHOT, .power = 2, .row = OWN + 6, .weight = 50, .phase = 2, .release = OWN + 7, .windup = 30, .hits = 3}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Petey Piranha", 85, 1, 85, 80),
     .moves = {{.kind = MV_RUSH, .power = 5, .row = OWN, .weight = 55, .release = OWN + 1, .windup = 14},
               {.kind = MV_SHOT, .power = 3, .row = OWN, .weight = 45, .status = ST_POISON, .statusTurns = 2, .statusChance = 50, .release = OWN + 1, .windup = 14},
               {.kind = MV_QUAKE, .power = 3, .row = OWN + 2, .weight = 0, .phase = 1, .status = ST_DIZZY, .statusTurns = 1, .statusChance = 30, .release = OWN + 3, .windup = 10, .pre = 1, .partner = 3},
               {.kind = MV_WARN, .row = OWN + 4, .weight = 0, .phase = 2, .uses = 1, .pre = 1},
               {.kind = MV_ALL, .power = 3, .row = OWN + 5, .weight = 0, .phase = 2, .release = OWN + 6, .windup = 25, .pre = 1, .partner = 3, .fx = FX_HURRICANE}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Mizzter Blizzard", 85, 1, 85, 70),
     .moves = {{.kind = MV_SHOT, .power = 4, .row = OWN, .weight = 50, .element = EL_ICE, .release = OWN, .windup = 30},
               {.kind = MV_RUSH, .power = 4, .row = OWN + 1, .weight = 50, .release = OWN + 2, .windup = 10},
               {.kind = MV_ALL, .power = 2, .row = OWN + 1, .weight = 0, .element = EL_ICE, .status = ST_FREEZE, .statusTurns = 1, .statusChance = 30, .release = OWN + 3, .windup = 15, .pre = 1, .partner = 2, .fx = FX_ICY_BREATH},
               {.kind = MV_HEAL, .power = 15, .row = OWN + 2, .weight = 0, .phase = 2, .uses = 1, .pre = 1},
               {.kind = MV_WARN, .row = OWN + 1, .weight = 0, .phase = 2, .next1 = 6, .pre = 1, .cooldown = 3},
               {.kind = MV_ALL, .power = 5, .row = OWN, .weight = 0, .phase = 3, .element = EL_ICE, .status = ST_FREEZE, .statusTurns = 1, .statusChance = 40, .release = OWN, .windup = 30, .partner = 5, .fx = FX_ICY_BREATH}},
     .immune = IM_ICE, .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Kamek", 90, 1, 60, 44),
     .moves = {{.kind = MV_SHOT, .power = 5, .row = OWN, .weight = 55, .phase = 1, .release = OWN + 1, .windup = 18, .fx = FX_SPELL},
               {.kind = MV_SHOT, .power = 2, .row = OWN + 2, .weight = 45, .release = OWN + 3, .windup = 13, .hits = 3, .fx = FX_SPELL},
               {.kind = MV_SHOT, .power = 1, .row = OWN, .weight = 0, .status = ST_SHRINK, .statusTurns = 3, .statusChance = 80, .release = OWN + 4, .windup = 23, .pre = 1, .fx = FX_SPELL},
               {.kind = MV_RUSH, .power = 6, .row = OWN + 5, .weight = 50, .phase = 2, .release = OWN + 6, .windup = 10},
               {.kind = MV_WARN, .row = OWN + 7, .weight = 0, .phase = 2, .pre = 1, .cooldown = 3},
               {.kind = MV_ALL, .power = 3, .row = OWN, .weight = 0, .phase = 2, .release = OWN + 1, .windup = 23, .pre = 1, .partner = 3, .fx = FX_GROUND_BOLTS}},
     .fly = 10, .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Bowser Jr.", 95, 2, 70, 60),
     .moves = {{.kind = MV_RUSH, .power = 5, .row = OWN, .weight = 50, .release = OWN + 1, .windup = 15},
               {.kind = MV_RUSH, .power = 5, .row = OWN, .weight = 50, .phase = 1, .release = OWN + 2, .windup = 10},
               {.kind = MV_SHOT, .power = 4, .row = OWN + 3, .weight = 0, .phase = 1, .element = EL_FIRE, .status = ST_BURN, .statusTurns = 2, .statusChance = 30, .release = OWN + 4, .windup = 36, .pre = 1, .fx = FX_SPIT_FIRE},
               {.kind = MV_WARN, .row = OWN + 5, .weight = 0, .phase = 2, .pre = 1, .cooldown = 3},
               {.kind = MV_RUSH, .power = 2, .row = OWN + 6, .weight = 50, .phase = 2, .release = OWN + 7, .windup = 6, .hits = 3},
               {.kind = MV_QUAKE, .power = 3, .row = OWN + 8, .weight = 0, .phase = 2, .release = OWN + 9, .windup = 48, .pre = 1, .partner = 3}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Bowser", 110, 2, 85, 80),
     .moves = {{.kind = MV_RUSH, .power = 7, .row = OWN, .weight = 50, .release = OWN + 1, .windup = 17},
               {.kind = MV_ALL, .power = 4, .row = OWN + 2, .weight = 50, .element = EL_FIRE, .status = ST_BURN, .statusTurns = 2, .statusChance = 30, .release = OWN + 3, .windup = 39, .partner = 4, .post = OWN + 4, .fx = FX_FIRE_BREATH},
               {.kind = MV_QUAKE, .power = 4, .row = OWN + 5, .weight = 0, .release = OWN + 6, .windup = 15, .pre = 1, .partner = 4, .post = OWN + 7},
               {.kind = MV_ALL, .power = 1, .row = OWN + 8, .weight = 0, .release = OWN + 3, .windup = 30, .pre = 1, .partner = 1, .post = OWN + 4}},
     .spawn1 = GIANT, .fleeMsg = 1, .phaseAt = 50, .exit = EXIT_TRANSFORM, .talkRow = TALK},
    {BOSS("Megasparkle Goomba", 70, 1, 85, 80),
     .moves = {{.kind = MV_RUSH, .power = 4, .row = OWN, .weight = 50, .release = OWN + 1, .windup = 10},
               {.kind = MV_ALL, .power = 2, .row = OWN, .weight = 50, .release = OWN + 2, .windup = 6, .partner = 2, .fx = FX_ROD_WAVE},
               {.kind = MV_QUAKE, .power = 3, .row = OWN + 3, .weight = 0, .status = ST_DIZZY, .statusTurns = 1, .statusChance = 40, .release = OWN + 4, .windup = 6, .pre = 1, .partner = 3}},
     .enter = ENTER_PLACE},
    {BOSS("Tower Power Pokey", 75, 0, 60, 50),
     .moves = {{.kind = MV_RUSH, .power = 2, .row = OWN, .weight = 100, .release = OWN + 1, .windup = 6, .hits = 2},
               {.kind = MV_ALL, .power = 2, .row = OWN + 2, .weight = 0, .release = OWN + 3, .windup = 20, .pre = 1, .partner = 2, .fx = FX_ROD_WAVE}},
     .enter = ENTER_PLACE, .hazard = HZ_SPIKE},
    {BOSS("Bowser", 110, 3, 100, 100),
     .moves = {{.kind = MV_QUAKE, .power = 6, .row = OWN, .weight = 50, .status = ST_DIZZY, .statusTurns = 1, .statusChance = 30, .release = OWN + 1, .windup = 20, .partner = 6},
               {.kind = MV_SHOT, .power = 8, .row = OWN + 2, .weight = 50, .element = EL_FIRE, .release = OWN + 3, .windup = 29},
               {.kind = MV_ALL, .power = 5, .row = OWN + 2, .weight = 0, .element = EL_FIRE, .status = ST_BURN, .statusTurns = 2, .statusChance = 50, .release = OWN + 4, .windup = 29, .pre = 1, .partner = 5, .post = OWN + 5, .fx = FX_FIRE_BREATH}},
     .enter = ENTER_PLACE},
};
const Pm64BossSet SET = {"ss", UNITS, COUNT, BOWSER};

}  // namespace

extern const CastSet g_SsBosses = {GAME_SS, &SET, CASTS};

}  // namespace fights
}  // namespace linked
