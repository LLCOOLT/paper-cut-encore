// Super Paper Mario's bosses, written down for linked_fights.cpp: eight of its cast and Mr. L's rematch in Brobot L-type.
// Their fights there are of another kind, so each here is Paper Cut's own design (spm_bosses_aurora.c for the GameCube game says
// it at length): the same HP, attacks, defence, turns and lines, and their models' own animations.
#include "linked_fights.h"
#include "wld/btl/constants.h"

namespace linked {
namespace fights {
namespace {

using namespace wld::btl;

// The first rows of every one of them.
enum { STAND, WALK, RUN, HURT, TALK, OWN };
#define ROWS "S1|S0|Z1|Z0", "W1|W0|R1|S1", "R1|R0|W1|W0|S1", "D1|D0|S1", "T1|T0|S1"

const char* const FRACKTAIL_ANIMS[] = {ROWS, "S4a|S2|T1", "S4d|S4b|M1", "S3|S2b|S2", "S4c|S2|S1b", "I1|S2|S1b", "M1|H1|S1b"};
const char* const OCHUNKS_ANIMS[] = {ROWS, "A1a|A1", "A1c|A1", "A2a|A2b|A2", "A2c|A2", "J1|J0", "J4|J3|J0", "A3a|A3"};
const char* const FRANCIS_ANIMS[] = {ROWS, "A1a|A1", "A1b|A1c|A1", "P1a|P1|A1", "P1b|P1c|P1|A1", "T1|S1"};
const char* const MIMI_ANIMS[] = {ROWS, "A1|A0", "A2|A1", "R1|S1", "A3|A1", "R1|S1"};
const char* const TRUE_MIMI_ANIMS[] = {ROWS, "A1|A0", "A1|A0", "A3a|A3", "A3c|A3", "A2|A0", "A2|A4|A0"};
const char* const MR_L_ANIMS[] = {ROWS, "J1a|J1|S1", "J1b|J1", "J1c|J1b|J1", "A1a|A1|A0|S1", "A1b|A1|A0|S1", "T1|S1"};
const char* const BROBOT_ANIMS[] = {ROWS, "A1a|A1", "A5a|A1c|A1b|A1", "A2a|A2|A1", "A2b|A2|A1", "A3a|A3", "A3c|A3b|A3"};
const char* const L_TYPE_ANIMS[] = {ROWS, "A5a|A5|A1a|A1", "A5b|A5|A1b|A1", "A6a|A6|A2a|A2", "A6b|A6|A2b|A2", "A2a|A2", "A2c|A2b|A2", "A3a|A3", "A3c|A3b|A3", "D4a|D4|D1"};
const char* const DIMENTIO_ANIMS[] = {ROWS, "A1a|A1", "A1c|A1b|A1", "A2a|A2", "A2b|A2", "A3a|A3", "A3b|A3", "A4a|A4", "A4b|A4"};
const char* const BONECHILL_ANIMS[] = {ROWS, "A1a|A1", "A1b|A1c|A1", "A2a|A2", "A2b|A2c|A2", "A3a|A3", "A3b|A3", "A4a|A4", "A4b|A4", "A4c|A4d|A4e|A4"};
const char* const BLECK_ANIMS[] = {ROWS, "A1a|A1", "A1b|A1c|A1", "A2a|A2", "A2b|A2c|A2", "A3a|A3", "A3b|A3c|A3", "A4a|A4", "A4c|A4d|A4", "A4e|A4f|A4g|A4"};

// (a move's extras stand at the same place as the move below)
const MoveExtra FRACKTAIL_EXTRAS[BOSS_MOVES] = {{}, {}, {.every = 3}};
const MoveExtra OCHUNKS_EXTRAS[BOSS_MOVES] = {{}, {.prop = "MOBJ_dodon_block"}, {.every = 3}};
const MoveExtra FRANCIS_EXTRAS[BOSS_MOVES] = {
    {}, {.prop = "e_kamere_bom"}, {.from = 2, .status = STATUS_DODGE, .statusPower = 1, .statusTurns = 2}, {.status = STATUS_TUYOTUYO, .statusPower = 2, .statusTurns = 3}};
const MoveExtra MIMI_EXTRAS[BOSS_MOVES] = {{.prop = "e_3D_manera_ruby"}, {}, {.from = 2, .status = STATUS_DODGE, .statusPower = 1, .statusTurns = 2}};
const MoveExtra TRUE_MIMI_EXTRAS[BOSS_MOVES] = {{}, {}, {.every = 3}};
const MoveExtra MR_L_EXTRAS[BOSS_MOVES] = {{}, {}, {}, {}, {.every = 4}, {}};
const MoveExtra BROBOT_EXTRAS[BOSS_MOVES] = {{}, {.isScattered = true, .prop = "e_lui_robo_missile"}, {.every = 3}};
const MoveExtra L_TYPE_EXTRAS[BOSS_MOVES] = {
    {.prop = "e_lui_robo_hand"}, {.prop = "e_lui_robo_hige"}, {.isScattered = true, .prop = "e_lui_robo_missile"}, {.every = 3}};
const MoveExtra DIMENTIO_EXTRAS[BOSS_MOVES] = {{.prop = "MOBJ_dmen_block_b"}, {.isScattered = true, .prop = "MOBJ_dmen_block_b"}, {.every = 4}};
const MoveExtra BONECHILL_EXTRAS[BOSS_MOVES] = {{.every = 3}, {.prop = "e_shinigami_ice"}};
const MoveExtra BLECK_EXTRAS[BOSS_MOVES] = {{}, {}, {.every = 4, .attackDown = 2, .attackDownChance = 80}};

const char* const FRACKTAIL_LINES[] = {"pc_spmb_ph3"};
const char* const OCHUNKS_LINES[] = {"pc_spmb_ph0"};
const char* const FRANCIS_LINES[] = {"pc_spmb_ph4"};
const char* const MIMI_LINES[] = {"pc_spmb_ph1"};
const char* const MR_L_LINES[] = {"pc_spmb_ph5", "pc_spmb_sc5", "pc_spmb_mk5"};
const char* const L_TYPE_LINES[] = {"pc_spmb_ph5l"};
const char* const DIMENTIO_LINES[] = {"pc_spmb_ph2"};
const char* const BONECHILL_LINES[] = {"pc_spmb_ph6"};
const char* const BLECK_LINES[] = {"pc_spmb_ph7"};

// Brobot L-type is put together from the disc's parts: its body over two feet, a fist on either side.
const Limb L_TYPE_LIMBS[] = {{"e_lui_robo", 0.0f, 65.0f, 0.0f, 1.0f},
                             {"e_lui_robo_foot", -30.0f, 0.0f, 25.0f, 1.6f},
                             {"e_lui_robo_foot", 30.0f, 0.0f, -25.0f, 1.6f},
                             {"e_lui_robo_hand", -62.0f, 103.0f, 15.0f, 1.6f},
                             {"e_lui_robo_hand", 90.0f, 109.0f, -15.0f, 1.6f}};

enum Id { FRACKTAIL = 1, OCHUNKS, FRANCIS, MIMI, MR_L, DIMENTIO, BONECHILL, BLECK, L_TYPE, TRUE_MIMI, BROBOT, MR_L_AGAIN, COUNT = MR_L_AGAIN };

#define LOOK(file, rows) file, rows, static_cast<int>(sizeof(rows) / sizeof(*rows))
#define LINES(lines) lines, static_cast<int>(sizeof(lines) / sizeof(*lines))
const Cast CASTS[COUNT] = {
    {LOOK("e_zun_all", FRACKTAIL_ANIMS), "Fracktail", "pc_spmb_t3", LINES(FRACKTAIL_LINES), FRACKTAIL_EXTRAS, -1, false, "btl_boss_stg1"},
    {LOOK("e_ddtas", OCHUNKS_ANIMS), "O'Chunks", "pc_spmb_t0", LINES(OCHUNKS_LINES), OCHUNKS_EXTRAS, 0, false, "btl_dodontas"},
    {LOOK("e_kamere", FRANCIS_ANIMS), "Francis", "pc_spmb_t4", LINES(FRANCIS_LINES), FRANCIS_EXTRAS, 0, false, "btl_boss_stg3"},
    {LOOK("e_2D_manera", MIMI_ANIMS), "Mimi", "pc_spmb_t1", LINES(MIMI_LINES), MIMI_EXTRAS, 0, false, "btl_manera"},
    {LOOK("e_dark_luigi", MR_L_ANIMS), "Mr. L", "pc_spmb_t5", LINES(MR_L_LINES), MR_L_EXTRAS, 0, false, "btl_boss_stg4", nullptr, 0, true},
    {LOOK("e_dmen", DIMENTIO_ANIMS), "Dimentio", "pc_spmb_t2", LINES(DIMENTIO_LINES), DIMENTIO_EXTRAS, 0, false, "btl_demen1"},
    {LOOK("e_shinigami", BONECHILL_ANIMS), "Bonechill", "pc_spmb_t6", LINES(BONECHILL_LINES), BONECHILL_EXTRAS, 0, false, "btl_boss_stg7"},
    {LOOK("e_jigen", BLECK_ANIMS), "Count Bleck", "pc_spmb_t7", LINES(BLECK_LINES), BLECK_EXTRAS, 6, false, "btl_mr_zigen1"},
    {LOOK("e_lui_robo", L_TYPE_ANIMS), "Brobot L-type", "pc_spmb_t5l", LINES(L_TYPE_LINES), L_TYPE_EXTRAS, 0, false, "btl_boss_stg4", L_TYPE_LIMBS, 5},
    {LOOK("e_3D_manera", TRUE_MIMI_ANIMS), "Mimi", "pc_spmb_t1", LINES(MIMI_LINES), TRUE_MIMI_EXTRAS, 0, true, nullptr},
    {LOOK("e_lui_robo", BROBOT_ANIMS), "Mr. L", "pc_spmb_t5", LINES(MR_L_LINES), BROBOT_EXTRAS, 0, true, nullptr},
    {LOOK("e_dark_luigi", MR_L_ANIMS), "Mr. L", "pc_spmb_t5l", LINES(MR_L_LINES), MR_L_EXTRAS, 0, true, nullptr, nullptr, 0, true},
};

// A move's row is its wind-up; `release`: what it lets go in. The heights are the most that they are drawn high.
#define BOSS(name, hp, defense, height, width) name, 0, 0, 0, -1, 1.0f, 0, hp, defense, width, height, STAND, WALK, RUN, HURT
#define MR_L_MOVES(up)                                                                                                                       \
    {                                                                                                                                        \
        {.kind = MV_JUMP, .power = 2 + up, .row = OWN + 1, .weight = 30, .sfx = "SFX_BS_LUIGI_JUMP1", .release = OWN + 2, .hits = 2},           \
            {.kind = MV_SLAM, .power = 2 + up, .row = OWN + 1, .weight = 20, .sfx = "SFX_BS_LUIGI_JUMP1", .release = OWN + 2, .hits = 2},       \
            {.kind = MV_RUSH, .power = 4 + up, .row = OWN + 3, .weight = 30, .release = OWN + 4, .windup = 14},                                 \
            {.kind = MV_RUSH, .power = 5 + up, .row = OWN + 3, .weight = 20, .release = OWN + 4, .windup = 34},                                 \
            {.kind = MV_SLAM, .power = 5 + up, .row = OWN + 1, .weight = 0, .sfx = "SFX_BS_LUIGI_LAND1", .element = EL_FIRE, .status = ST_BURN,  \
             .statusTurns = 2, .statusChance = 30, .release = OWN + 2, .pre = 1, .wind = "SFX_BS_LUIGI_ITEM_USE1", .fx = FX_SPIT_FIRE},         \
        {                                                                                                                                    \
            .kind = MV_CHARGE, .power = 2, .row = OWN + 5, .weight = 0, .cooldown = 2, .go = "SFX_BS_LUIGI_ITEM_USE1"                          \
        }                                                                                                                                    \
    }

const Pm64Boss UNITS[COUNT] = {
    {BOSS("Fracktail", 75, 0, 64, 110),
     .moves = {{.kind = MV_RUSH, .power = 3, .row = OWN, .weight = 55, .sfx = "SFX_BS_ZNB_BITE1", .release = OWN + 1, .windup = 16, .wind = "SFX_BS_ZNB_VOICE2"},
               {.kind = MV_ALL, .power = 2, .row = OWN + 2, .weight = 45, .sfx = "SFX_BS_ZNB_LR_ATTACK1", .release = OWN + 3, .partner = 2},
               {.kind = MV_QUAKE, .power = 2, .row = OWN + 5, .weight = 0, .sfx = "SFX_BS_ZNB_FRONT_ATTACK1", .status = ST_DIZZY, .statusTurns = 1, .statusChance = 30, .pre = 1, .partner = 2}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("O'Chunks", 80, 0, 56, 60),
     .moves = {{.kind = MV_RUSH, .power = 3, .row = OWN, .weight = 55, .sfx = "SFX_BS_DDN_CLASH1", .release = OWN + 1, .windup = 16, .wind = "SFX_BS_DDN_POSE_BAKA1"},
               {.kind = MV_SHOT, .power = 4, .row = OWN + 2, .weight = 45, .sfx = "SFX_BS_DDN_BLOCK_BREAK1", .release = OWN + 3, .windup = 20, .go = "SFX_BS_DDN_BLOCK_THROW1"},
               {.kind = MV_QUAKE, .power = 2, .row = OWN + 5, .weight = 0, .sfx = "SFX_BS_DDN_CRASH_LANDING1", .status = ST_DIZZY, .statusTurns = 1, .statusChance = 40, .pre = 1, .partner = 2},
               {.kind = MV_CHARGE, .power = 3, .row = OWN + 6, .weight = 0, .phase = 2, .next1 = 1, .pre = 1, .cooldown = 3, .go = "SFX_BS_DDN_POSE_DRUMING1"}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Francis", 85, 1, 56, 60),
     .moves = {{.kind = MV_SHOT, .power = 4, .row = OWN, .weight = 55, .sfx = "SFX_BS_CMK_PAKU1", .release = OWN + 1, .windup = 16, .go = "SFX_BS_CMK_TONGUE_GO1"},
               {.kind = MV_SHOT, .power = 4, .row = OWN + 2, .weight = 45, .element = EL_BLAST, .release = OWN + 3, .windup = 20, .go = "SFX_BS_CMK_HAKIDASU1", .fx = FX_BOMB},
               {.kind = MV_WARN, .row = OWN + 4, .weight = 0, .pre = 1, .cooldown = 3, .go = "SFX_BS_CMK_APPEAR1"},
               {.kind = MV_WARN, .row = OWN + 4, .weight = 0, .phase = 2, .uses = 1, .pre = 1}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Mimi", 95, 0, 44, 32),
     .moves = {{.kind = MV_SHOT, .power = 1, .row = OWN, .weight = 50, .sfx = "SFX_BS_MONELA_MONEY_LANDING2", .release = OWN + 1, .windup = 20, .hits = 3, .wind = "SFX_BS_MONELA_MONEY_BORN1", .go = "SFX_BS_MONELA_MONEY_THROW1"},
               {.kind = MV_RUSH, .power = 4, .row = OWN + 2, .weight = 50, .release = OWN + 3, .windup = 16, .wind = "SFX_BS_MONELA_ROLL_START1"},
               {.kind = MV_WARN, .row = OWN + 4, .weight = 0, .pre = 1, .cooldown = 3}},
     .spawn1 = TRUE_MIMI, .fleeMsg = 1, .phaseAt = 50, .exit = EXIT_TRANSFORM, .talkRow = TALK},
    {BOSS("Mr. L", 95, 0, 40, 30), .moves = MR_L_MOVES(0), .spawn1 = BROBOT, .fleeMsg = 1, .phaseAt = 50, .exit = EXIT_TRANSFORM, .startMsg = 2, .talkRow = TALK},
    {BOSS("Dimentio", 110, 1, 48, 36),
     .moves = {{.kind = MV_SHOT, .power = 6, .row = OWN, .weight = 50, .sfx = "SFX_BS_DMN_FLAME_BOMB1", .element = EL_BLAST, .release = OWN + 1, .windup = 20, .go = "SFX_BS_DMN_MAGIC_THROW1", .fx = FX_BOMB},
               {.kind = MV_SHOT, .power = 3, .row = OWN + 2, .weight = 50, .element = EL_BLAST, .release = OWN + 3, .windup = 20, .hits = 3, .wind = "SFX_BS_DMN_MAGIC_HAND_UP1", .go = "SFX_BS_DMN_MAGIC_THROW1", .fx = FX_BOMB},
               {.kind = MV_SHOT, .power = 2, .row = OWN + 4, .weight = 0, .status = ST_STOP, .statusTurns = 2, .statusChance = 70, .release = OWN + 5, .windup = 20, .pre = 1, .go = "SFX_BS_DMN_SNAP_FINGER1", .fx = FX_SPELL},
               {.kind = MV_WARN, .row = OWN + 6, .weight = 0, .phase = 2, .next1 = 5, .pre = 1, .cooldown = 3, .post = OWN + 7},
               {.kind = MV_ALL, .power = 5, .row = OWN + 4, .weight = 0, .phase = 3, .sfx = "SFX_BS_DMN_FLAME_BOMB1", .element = EL_BLAST, .release = OWN + 5, .partner = 5, .fx = FX_BOMB}},
     .fly = 12, .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Bonechill", 95, 2, 64, 90),
     .moves = {{.kind = MV_ALL, .power = 3, .row = OWN, .weight = 0, .sfx = "SFX_BS_SINI_COLD_BREATH1", .element = EL_ICE, .status = ST_FREEZE, .statusTurns = 1, .statusChance = 30, .release = OWN + 1, .pre = 1, .partner = 3, .fx = FX_ICY_BREATH},
               {.kind = MV_SHOT, .power = 6, .row = OWN + 2, .weight = 50, .sfx = "SFX_BS_SINI_TURARA_BREAK1", .element = EL_ICE, .release = OWN + 3, .windup = 20, .go = "SFX_BS_SINI_ICE_CANON1"},
               {.kind = MV_RUSH, .power = 6, .row = OWN + 4, .weight = 50, .sfx = "SFX_BS_SINI_WALL_HIT1", .release = OWN + 5, .windup = 16, .wind = "SFX_BS_SINI_SAKEBI1"},
               {.kind = MV_WARN, .row = OWN + 6, .weight = 0, .phase = 2, .next1 = 5, .pre = 1, .cooldown = 3},
               {.kind = MV_ALL, .power = 6, .row = OWN + 7, .weight = 0, .phase = 3, .sfx = "SFX_BS_SINI_ICE_CANON2", .element = EL_ICE, .status = ST_FREEZE, .statusTurns = 1, .statusChance = 50, .release = OWN + 8, .partner = 6, .fx = FX_ICY_BREATH}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Count Bleck", 105, 2, 56, 44),
     .moves = {{.kind = MV_SHOT, .power = 8, .row = OWN, .weight = 50, .sfx = "SFX_BS_ZIGEN_ANKOKU_BOMB1", .release = OWN + 1, .windup = 20, .go = "SFX_BS_ZIGEN_MINIANKOKU_THROW1", .fx = FX_SPELL},
               {.kind = MV_ALL, .power = 4, .row = OWN + 2, .weight = 50, .sfx = "SFX_BS_ZIGEN_ANKOKU_SHOOT1", .release = OWN + 3, .partner = 4, .fx = FX_ROD_WAVE},
               {.kind = MV_SHOT, .power = 1, .row = OWN + 4, .weight = 0, .sfx = "SFX_BS_ZIGEN_SLOW_EFFECT1", .release = OWN + 5, .windup = 20, .pre = 1, .go = "SFX_BS_ZIGEN_MINIANKOKU_THROW1", .fx = FX_SPELL},
               {.kind = MV_WARN, .row = OWN + 6, .weight = 0, .phase = 2, .next1 = 5, .pre = 1, .cooldown = 2},
               {.kind = MV_ALL, .power = 8, .row = OWN + 7, .weight = 0, .phase = 3, .sfx = "SFX_BS_ZIGEN_HOLE1", .release = OWN + 8, .partner = 8, .fx = FX_ROD_WAVE},
               {.kind = MV_ALL, .power = 1, .row = OWN + 6, .weight = 0, .phase = 3, .sfx = "SFX_BS_ZIGEN_KASOKU_EFFECT1", .windup = 6, .partner = 1, .fx = FX_ROD_WAVE}},
     .lowAt = 51, .lowMsg = 1, .talkRow = TALK},
    {BOSS("Brobot L-type", 110, 2, 72, 90),
     .moves = {{.kind = MV_SHOT, .power = 6, .row = OWN, .weight = 35, .release = OWN + 1, .windup = 20, .wind = "SFX_BS_SLRB_HAND_MOVE1", .go = "SFX_BS_SLRB_HAND_FRY1"},
               {.kind = MV_SHOT, .power = 3, .row = OWN + 2, .weight = 30, .release = OWN + 3, .windup = 20, .hits = 2, .wind = "SFX_BS_SLRB_H_CUTTER1", .go = "SFX_BS_SLRB_H_CUTTER_FLY1"},
               {.kind = MV_SHOT, .power = 3, .row = OWN + 4, .weight = 35, .element = EL_BLAST, .release = OWN + 5, .windup = 16, .hits = 3, .fx = FX_BOMB},
               {.kind = MV_QUAKE, .power = 4, .row = OWN + 7, .weight = 0, .sfx = "SFX_BS_SLRB_HAND_ATTACK2", .pre = 1, .partner = 4}},
     .spawn1 = MR_L_AGAIN, .fleeMsg = 1, .phaseAt = 50, .exit = EXIT_TRANSFORM, .talkRow = OWN + 8},
    {BOSS("Mimi", 95, 1, 56, 60),
     .moves = {{.kind = MV_RUSH, .power = 1, .row = OWN, .weight = 50, .release = OWN + 1, .windup = 12, .hits = 4, .wind = "SFX_BS_MONELA_STEP1"},
               {.kind = MV_RUSH, .power = 5, .row = OWN + 2, .weight = 50, .sfx = "SFX_BS_MONELA_BATABATA1", .release = OWN + 3, .windup = 16, .wind = "SFX_BS_MONELA_ROLL_START1"},
               {.kind = MV_ALL, .power = 3, .row = OWN + 4, .weight = 0, .sfx = "SFX_BS_MONELA_MONEY_WAVE1", .release = OWN + 5, .pre = 1, .partner = 3}},
     .enter = ENTER_PLACE},
    {BOSS("Mr. L", 95, 2, 64, 70),
     .moves = {{.kind = MV_RUSH, .power = 5, .row = OWN, .weight = 50, .sfx = "SFX_BS_LRB_OSITUBUSI1", .release = OWN + 1, .windup = 16, .wind = "SFX_BS_LRB_ATTACK1"},
               {.kind = MV_SHOT, .power = 2, .row = OWN + 2, .weight = 50, .element = EL_BLAST, .release = OWN + 3, .windup = 16, .hits = 3, .fx = FX_BOMB},
               {.kind = MV_QUAKE, .power = 3, .row = OWN + 5, .weight = 0, .sfx = "SFX_BS_LRB_OSITUBUSI1", .pre = 1, .partner = 3}},
     .enter = ENTER_DROP},
    {BOSS("Mr. L", 110, 1, 40, 30), .moves = MR_L_MOVES(1), .enter = ENTER_DROP, .talkRow = TALK},
};
const Pm64BossSet SET = {"spm", UNITS, COUNT, L_TYPE};

}  // namespace

extern const CastSet g_SpmBosses = {GAME_SPM, &SET, CASTS};

}  // namespace fights
}  // namespace linked
