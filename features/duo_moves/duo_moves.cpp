// Bros. Attacks and duo moves: two fighters spend both their moves on one attack, each with presses of his own.
//
// The moves are Paper Cut's: their scripts (extern/paper_cut/src/common/bros_moves_pc.c, duo_team_*_pc.c) are played by features/gc_scripts,
// with the engine of their presses in features/gc_scripts/team_host.c. Here is what that asks of this game's battle, how the moves come into
// its lists, and the buttons over the two. They are weapons in the game's own table, so that choosing, paying, aiming, defence, badges,
// counters and statuses are the game's.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "battle_ui/battle_ui.h"
#include "brothers/brothers.h"
#include "coop/coop.h"
#include "encore/duo_moves.h"
#include "encore/feature_events.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "gc_scripts/pm64_host.h"
#include "gc_scripts/team_host.h"
#include "paper_cut/online_versus.h"
#include "port/labs.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "online/online.h"
#include "paper_cut/gc_scripts.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/text_tags.h"
#include "partner_voices/partner_voices.h"
#include "port/achievements.h"
#include "port/dojo.h"
#include "port/dojo_results.h"
#include "port/gameplus.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

namespace {

using namespace wld::btl;
using data::WEAPON;
using unit::BTLUNIT;

enum Need { NEED_NOTHING, NEED_BOOTS, NEED_HAMMER };

/** The names, what the menus say of them, and whose presses are told how, as Paper Cut has them in English. */
const struct {
    const char *name, *about, *helpOne, *helpTwo;
} TEXTS[TEAM_MOVES] = {
#define HELP_TIMED "Press {A} on Mario's turns and {B} on Luigi's!", "Each player presses {A} as their brother's turn comes!"
#define HELP_HOLD "{A} is Mario's, {B} Luigi's: press as he lands, or let go at the mark!", "Press {A} as your brother lands, or let go at the meter's mark!"
    {"Leapfrog Stomp", "The brothers stomp in turn, faster\nand faster. Cheap; keep the chain going!", HELP_TIMED},
    {"Catapult Hammer", "One hammer flings the other high.\nGrounds fliers; reaches the ceiling.", HELP_HOLD},
    {"Pinwheel Line", "Spin from enemy to enemy down the\nline. Pierces Defense.", HELP_TIMED},
    {"Ember Fan", "Mash to fan the Fire Flower's\nflames onto every enemy. Burns!", "Mash {A} and {B} to fan the flames!", "Both players mash {A} to fan the flames!"},
    {"Fault Line", "Slam in turn, then together: a\nquake that flips shells.", "{A} on Mario's slams, {B} on Luigi's, then both at once!", "Press {A} on your brother's slams, then both together!"},
    {"Piggyback Smash", "Ride your brother's shoulders and\nhammer from above. Safe from spikes.", HELP_HOLD},
    {"Spotlight Encore", "Strike Stylish poses in turn. Each\none wins the crowd's Star Power.", "Press {A} as Mario's pose peaks and {B} as Luigi's!", "Press {A} as your brother's pose peaks!"},
#undef HELP_TIMED
#undef HELP_HOLD
#define HELP "Press {A} on Mario's cue and {B} on your partner's!", "Each player presses {A} on their own cue!"
    {"Twin Bonk", "Goombella finds the weak spot: her\nbonk after Mario's pierces Defense.", HELP},
    {"Shell Stomp", "Koops's shell cracks the armour as\nMario lands: Defense -1.", HELP},
    {"Flutter Drop", "Yoshi pounds it first, then Mario.\nNever misses; reaches fliers.", HELP},
    {"Cloud Crush", "Mash, then Flurrie's gust slams it\ndown: fliers fall to the ground.", HELP},
    {"Shade Smash", "Vivian's Shade Fist and Mario's\nhammer: fire, for icy foes. Burns.", HELP},
    {"Blast Bounce", "Mash to light the fuse: the blast\nflips shells, safe from fiery foes.", HELP},
    {"Slap Smash", "Ms. Mowz's slap, Mario's hammer.\nA good one wins Star Power.", HELP},
    {"Bonk Barrage", "Mash together, then both stomp. It\npierces Defense and can daze.", HELP},
    {"Shell Quake", "Shell and hammer at once: flips\nshells, cracks Defense, can daze.", HELP},
    {"Yoshi Rush", "Mash, then pound it hard. Never\nmisses; lowers its Attack.", HELP},
    {"Gale Crush", "Flurrie's slam knocks fliers down\nand can put the enemy to sleep.", HELP},
    {"Inferno Smash", "Mash: Vivian's fire and Mario's\nhammer. Can't be guarded; burns.", HELP},
    {"Mega Blast", "Bobbery's big blast as Mario lands:\nflips shells, pierces Defense.", HELP},
    {"Dizzy Smash", "Slap and hammer: wins Star Power\nand can leave the enemy dizzy.", HELP},
#undef HELP
};
/** What the menus say of the partners' moves when they have no job (Labs > Duo moves with a job each). */
const char* const PLAIN_ABOUT[] = {
    "Mario and Goombella stomp the same\nenemy, one right after the other.",
    "Koops's shell slams in as Mario\nlands on top. Press together!",
    "Yoshi pounds the enemy first,\nthen Mario stomps it.",
    "Mash together, then Flurrie and\nMario drop onto one enemy.",
    "Vivian's Shade Fist and Mario's\nhammer. It can burn the enemy.",
    "Mash to light the fuse: Bobbery\nblows up as Mario lands.",
    "Ms. Mowz slaps the enemy, then\nMario's hammer follows through.",
    "Mash together, then both stomp.\nIt can leave the enemy dizzy.",
    "Koops's shell and Mario's hammer\nat once. It can daze the enemy.",
    "Mash together, then Yoshi and\nMario pound one enemy hard.",
    "Mario stomps, Flurrie slams down.\nIt can put the enemy to sleep.",
    "Mash together: Vivian's fire and\nMario's hammer. It burns.",
    "Bobbery's big blast as Mario\nlands. Press together!",
    "Ms. Mowz's slap and Mario's hammer.\nIt can leave the enemy dizzy.",
};
static_assert(sizeof(PLAIN_ABOUT) / sizeof(PLAIN_ABOUT[0]) == TEAM_MOVES - TEAM_BROS, "a text for each");

/** The two as they play now: the slots' units, and whose move of the turn it takes besides the actor's. */
struct Team {
    s32 unit[2] = {-1, -1};
    f64 takenAt[2] = {-1.0, -1.0};
};
Team s_Team;

BTLUNIT* FindUnit(int index) { return g_BattleWork != nullptr && g_BattleWork->m_Active && index >= 0 ? g_BattleWork->getUnit(index) : nullptr; }

bool HasPartnerMoves() {
    static const pce::paper_cut::Row s_DuoMoves("duo_moves", 0);  // Multiplayer > Duo moves: off, co-op and versus, always
    const s32 mode = s_DuoMoves;
    return mode == 2 || (mode == 1 && (pce::coop::GetPlayerCount() > 1 || pce::online::GetBattleSeat(g_BattleWork != nullptr ? g_BattleWork->getMario() : nullptr) >= 0 || pce::paper_cut::IsVersusOn()));
}

bool IsOn() { return HasPartnerMoves() || pce::brothers::HasAttacks(); }
bool IsBros(int move) { return move < TEAM_BROS; }

/** Mario's own partner; not a fighter of player 3 or 4. */
BTLUNIT* GetPartner() {
    BTLUNIT* party = g_BattleWork->getParty();
    return pce::coop::IsFighter(party) ? nullptr : party;
}

/** Who joins `unit` in `move`: his brother, or the other of Mario and his partner. */
BTLUNIT* GetOther(int move, const BTLUNIT* unit) {
    if (IsBros(move)) {
        return pce::brothers::GetBrother(unit);
    }
    BTLUNIT* const mario = g_BattleWork->getMario();
    return unit == mario ? GetPartner() : unit == GetPartner() ? mario : nullptr;
}

/** Whether the story, the partner's rank and the boots and hammer have come as far as `move`. */
bool IsKnown(int move, const BTLUNIT* unit) {
    static const pce::paper_cut::Row s_BrosAttacks("bros_attacks", 1);  // off, through the story, all at once
    const BTLUNIT* const other = GetOther(move, unit);
    if (other == nullptr) {
        return false;
    }
    if (IsBros(move)) {
        return pce::brothers::HasAttacks() && (s_BrosAttacks == 2 || pce::online::GetStarCount() >= teamMoveStars(move));
    }
    int rank = 0;
    const s32 party = teamMoveParty(move, &rank);
    const BTLUNIT* const partner = GetPartner();
    return HasPartnerMoves() && g_BattleWork->getPartyId(partner->m_Kind) == party && pouch::g_PouchData->party[party].lv >= rank;
}

/** Whether `unit` can play a part that asks for `need`. */
/** A foe has blocked this of `unit`'s commands. */
bool IsBlocked(const BTLUNIT* unit, s32 status) {
    s32 turns = 0, power = 0;
    const_cast<BTLUNIT*>(unit)->getStatus(status, &turns, &power);
    return turns != 0;
}

bool CanPlay(const BTLUNIT* unit, int need) {
    if (unit->m_KindId == UNITKIND_PARTY && !pce::brothers::GetBrother(unit) && IsBlocked(unit, STATUS_NO_WAZA)) {
        return false;
    }
    if ((need == NEED_HAMMER && IsBlocked(unit, STATUS_NO_HAMMER)) || (need == NEED_BOOTS && IsBlocked(unit, STATUS_NO_JUMP))) {
        return false;
    }
    const pouch::PouchData* const pouch = pouch::g_PouchData;
    const u32 rules = g_BattleWork->m_FieldBattleInfo != nullptr && g_BattleWork->m_FieldBattleInfo->m_SetData != nullptr
                          ? g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags : 0;
    if (need == NEED_HAMMER) {
        return pouch->hammerLv >= 1 && unit->m_BadgeJumpOnly == 0 && (rules & BATTLESET_FLAG_NO_HAMMER) == 0;
    }
    return need != NEED_BOOTS || (pouch->bootsLv >= 1 && unit->m_BadgeHammerOnly == 0 && (rules & BATTLESET_FLAG_NO_JUMP) == 0);
}

/** Whether `unit` still has a move in this turn that it can give. */
bool CanJoin(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Hp > 0 && unit->canAct() && unit->m_MoveCount > 0 &&
           unit->m_MultiItemState == UNIT_MOVE_STATE_NORMAL && unit->m_Status.m_OverTurnCount == 0 &&
           (unit->m_Attribute & unit::UNITATTR_Hide) == 0;
}

/** Whether one player has both of the two. */
bool IsOnePlayer(const BTLUNIT* unit, const BTLUNIT* other) {
    const int seat = pce::online::GetBattleSeat(unit);
    if (seat >= 0 && seat != pce::online::GetBattleSeat(other)) {
        return false;  // (two games' players, each of whom is player 1 of his own)
    }
    return pce::coop::GetPlayerOf(unit) == pce::coop::GetPlayerOf(other);
}

/** Which move the game's weapon is, -1: none. */
int GetMove(const WEAPON* weapon) {
    static const WEAPON* s_Weapons[TEAM_MOVES] = {};
    for (int i = 0; i < TEAM_MOVES && weapon != nullptr; i++) {
        if (s_Weapons[i] == nullptr && weapon->m_AttackEvent != nullptr && strncmp(weapon->m_Name, "GC_MOVE_", 8) == 0) {
            s_Weapons[i] = gc_scripts::GetWeapon(teamMoveWeapon(i));
        }
        if (s_Weapons[i] == weapon) {
            return i;
        }
    }
    return -1;
}

void SetTexts(int move, const WEAPON& weapon, bool isOne) {
    const auto& text = TEXTS[move];
    const auto set = [](const char* label, const char* english) {
        if (label != nullptr) {
            pce::features::SetText(label, pce::paper_cut::ToGameText(portTrMessage(english)));
        }
    };
    set(weapon.m_MsgName, text.name);
    set(weapon.m_MsgExplain, IsBros(move) || teamHostHasJobs() ? text.about : PLAIN_ABOUT[move - TEAM_BROS]);
    if (weapon.m_MsgAc != nullptr) {
        pce::features::SetText(weapon.m_MsgAc, pce::game_ui::WrapHelp(pce::paper_cut::ToGameText(portTrMessage(isOne ? text.helpOne : text.helpTwo))));
    }
}

/** The buttons of the slot's player: his own A, or, when one player has both, A for Mario and B for the other. */
const hid::BasePad& GetPad(int slot, u32* button, bool* isOne) {
    const BTLUNIT* const unit = FindUnit(s_Team.unit[slot]);
    const int player = pce::coop::GetPlayerOf(unit);
    *isOne = IsOnePlayer(unit, FindUnit(s_Team.unit[1 - slot]));
    *button = *isOne && slot == 1 ? hid::PAD_B : hid::PAD_A;
    // (player 1's own controller, also while the game reads another player's)
    return player > 0 ? pce::coop::GetPlayerPad(player) : hid::g_Manager->m_Pads.m_JoyPad;
}

/** The other's move of this turn is spent as well. */
void SpendMove(BTLUNIT* unit) {
    unit->m_MoveCount--;
    if (unit->m_MoveCount <= 0) {
        unit->m_MultiItemState = UNIT_MOVE_STATE_DONE;
        unit->m_MoveColorLvTarget = 96.0f;  // grey, as after a move of its own
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The buttons over the two
// ---------------------------------------------------------------------------------------------------------------------

const f32 HEAD = 26.0f;  // over the head, in the stage's units

bool GetPlaceOver(const BTLUNIT* unit, pce::hud::Point* place) {
    const math::Vec3& at = unit->m_Position;
    return pce::hud::ProjectBattle(math::Vec3(at.get_x(), at.get_y() + static_cast<f32>(unit->m_Height) + HEAD, at.get_z()), place);
}

/** The game's button, small and growing as its time comes, lit while a press counts. */
void ShowKey(size_t index, pce::hud::Point place, f32 scale, bool isB, bool isDue, bool isDown, bool isMash) {
    static pce::battle_ui::Marks s_Keys("AC_Parts_Key");
    s_Keys.get(index).without({"Lct_Check"}).set(place, scale,
                                                 {{"AC_Parts_Key_Type", 0, isB ? 1.0f : 0.0f},
                                                  {isMash ? "AC_Parts_Key_Mash" : isDown ? "AC_Parts_Key_Pressed" : isDue ? "AC_Parts_Key_1Push" : "AC_Parts_Key_Default", 1},
                                                  {isDue ? "AC_Parts_Key_Glow" : "AC_Parts_Key_Glow_Off", 3}});
}

/** The gauge of the game's commands, for a charge or the mashing. */
void ShowMeter(size_t index, pce::hud::Point place, f32 fill, bool isFull) {
    static pce::battle_ui::Marks s_Meters("AC_Gauge_Meter");
    const f32 part = fill * 100.0f;
    s_Meters.get(index)
        .without({"Lct_Key_L", "Lct_Key_R", "Lct_Stick", "Lct_Key", "Lct_Mash"})
        .set(place, 0.55f,
             {{"AC_Gauge_Meter_Type", 0, 2.0f},
              {"AC_Gauge_Meter_Key", 1},
              {"AC_Gauge_Meter_Point1", 2, 60.0f},
              {"AC_Gauge_Meter_Point2", 3, 99.0f},
              {"AC_Gauge_Meter_Up0", 5, part > 60.0f ? 61.0f : part},
              {"AC_Gauge_Meter_Up1", 6, part > 60.0f ? part : 0.0f},
              {"AC_Gauge_Meter_Up2", 7, part >= 100.0f ? part : 0.0f},
              {"AC_Gauge_Meter_Up3", 8, 0.0f},
              {"AC_Gauge_Meter_Down", 9, 100.0f},
              {isFull ? "AC_Gauge_Meter_Glow" : "AC_Gauge_Meter_Glow_Off", 10},
              {"AC_Gauge_Meter_Type_Glow", 11, isFull ? 2.0f : 0.0f}});
}

const f32 METER_LEFT = 175.0f, METER_UP = 74.0f;

pce::hud::Updater s_Cues([] {
    if (!pce::hud::IsInBattle() || teamMoveNow() < 0) {
        return;
    }
    static pce::battle_ui::Marks s_Checks("AC_Parts_Check"), s_Names("Battle_TargetName");
    const bool isOne = IsOnePlayer(FindUnit(s_Team.unit[0]), FindUnit(s_Team.unit[1]));
    for (int slot = 0; slot < 2; slot++) {
        TeamCue cue;
        const BTLUNIT* const unit = teamGetCue(slot, &cue) ? FindUnit(cue.unit) : nullptr;
        pce::hud::Point place;
        if (unit == nullptr || !GetPlaceOver(unit, &place)) {
            continue;
        }
        const f32 scale = 0.62f + 0.38f * (1.0f - cue.lead);
        if (cue.kind == TEAM_CUE_MASH) {
            const BTLUNIT* const other = FindUnit(s_Team.unit[1]);
            pce::hud::Point second;
            if (other != nullptr && GetPlaceOver(other, &second)) {
                place = {(place.x + second.x) * 0.5f, std::min(place.y, second.y)};
            }
            ShowMeter(slot, {place.x - METER_LEFT, place.y - METER_UP}, cue.fill, cue.isJudged && cue.result > 0);
            if (!cue.isJudged) {
                ShowKey(0, {place.x - (isOne ? 50.0f : 0.0f), place.y}, 0.9f, false, true, false, true);
                if (isOne) {
                    ShowKey(1, {place.x + 50.0f, place.y}, 0.9f, true, true, false, true);
                }
            }
            continue;
        }
        if (cue.isJudged) {
            s_Checks.get(slot).set(place, 0.8f, {{cue.result > 0 ? "AC_Parts_Check_Maru" : "AC_Parts_Check_Batsu"}});
            continue;
        }
        if (cue.kind == TEAM_CUE_HOLD) {
            ShowMeter(slot, {place.x - METER_LEFT, place.y - METER_UP}, cue.fill, cue.isDue);
        }
        ShowKey(slot, place, cue.kind == TEAM_CUE_HOLD ? 0.95f : scale, isOne && slot == 1, cue.isDue, cue.isHeld, false);
        if (!isOne) {
            const std::u16string name = pce::hud::GetText("COOP_TAG", {pce::hud::ToText(pce::coop::GetPlayerOf(unit) + 1)});
            pce::battle_ui::SetStrip(s_Names.get(slot), {place.x + 84.0f, place.y}, pce::battle_ui::MeasureStrip(name, 0.55f), 0.55f, name, true);
        }
    }
});

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// What features/gc_scripts/team_host.c asks
// ---------------------------------------------------------------------------------------------------------------------

extern "C" {

int teamHostHasJobs(void) { return portLabOn("team_attacks") != 0; }

int teamHostGetPair(int move, int actor, int pair[2]) {
    BTLUNIT* const unit = FindUnit(actor);
    BTLUNIT* const other = unit != nullptr ? GetOther(move, unit) : nullptr;
    if (other == nullptr || !CanJoin(other)) {
        return 0;
    }
    const bool isSecond = IsBros(move) ? pce::brothers::IsLuigi(unit) : unit != g_BattleWork->getMario();
    pair[isSecond ? 1 : 0] = unit->m_Id;
    pair[isSecond ? 0 : 1] = other->m_Id;
    s_Team = Team();
    s_Team.unit[0] = pair[0], s_Team.unit[1] = pair[1];
    return 1;
}
void teamHostBegin(int move, int actor, int other, int* isOne) {
    *isOne = IsOnePlayer(FindUnit(actor), FindUnit(other));
    if (IsBros(move)) {
        portAchievementCounterBit("bros_attacks", move);
    }
    g_BattleWork->m_UIManager->getUI<::wld::btl::ui::UIAC>()->m_AddAudience = true;
}
void teamHostFinish(int move, int, int other, int isAllGood) {
    if (BTLUNIT* const unit = FindUnit(other)) {
        SpendMove(unit);
    }
    if (g_ACHelpDisp.m_State != ACHELP_STATE_HIDDEN) {
        g_ACHelpDisp.m_State = ACHELP_STATE_HIDDEN;
        g_ACHelpDisp.m_Closing = true;
        g_ACHelpDisp.m_Speed = 10.0f;
    }
    int rank = 0;
    if (isAllGood && !IsBros(move)) {
        pce::partner_voices::PlayForDuo(teamMoveParty(move, &rank));
    }
}

/** While a team attack waits for presses, a click of the mouse is one (menu_mouse.cpp); `one`: one player presses for both. */
int portTeamAttackTakesPresses(int* one);
int portTeamAttackTakesPresses(int* one) {
    if (teamMoveNow() < 0) {
        return 0;
    }
    if (one != nullptr) {
        *one = IsOnePlayer(FindUnit(s_Team.unit[0]), FindUnit(s_Team.unit[1])) ? 1 : 0;
    }
    return 1;
}
int teamHostTakePress(int slot) {
    u32 button;
    bool isOne;
    const hid::BasePad& pad = GetPad(slot, &button, &isOne);
    if (s_Team.takenAt[slot] == gcHostTime()) {
        return 0;  // the same frame of the game: the scripts have two in it
    }
    s_Team.takenAt[slot] = gcHostTime();
    if (teamHostWhose(slot) == 2) {
        return 0;
    }
    return (pad.m_Trigger & button) != 0;
}
int teamHostIsHeld(int slot) {
    u32 button;
    bool isOne;
    const hid::BasePad& pad = GetPad(slot, &button, &isOne);
    const f32 x = pad.m_Sticks[0];
    return (pad.m_Hold & button) != 0 || (isOne ? (slot == 0 ? x < -0.5f : x > 0.5f) : fabsf(x) > 0.5f);
}
int teamHostWhose(int slot) {
    const int seat = pce::online::GetBattleSeat(FindUnit(s_Team.unit[slot]));
    return seat < 0 ? 0 : seat == pce::online::GetRoom().getSeat() ? 1 : 2;
}
void teamHostTellBeat(int key, int result, int presses) { pce::online::TellTeamBeat(key, result, presses); }
int teamHostTakeBeat(int key, int slot, int good, int perfect, int* result) {
    const int seats[2] = {pce::online::GetBattleSeat(FindUnit(s_Team.unit[slot < 0 ? 0 : slot])),
                          slot < 0 ? pce::online::GetBattleSeat(FindUnit(s_Team.unit[1])) : -1};
    return pce::online::TakeTeamBeat(key, seats, good, perfect, result) ? 1 : 0;
}
int teamHostGetAssist(void) { return pce_PlaysActionCommands() ? 2 : portGameplus("ac_attack_assist"); }
int teamHostGetTeamLevel(void) {
    portDojoDeclare();
    return portGameplus("ac_attack_assist") == 3 ? *gPortDojoAssist[PORT_DOJO_TEAM] : 0;
}
void teamHostJudged(int slot, int isTimed, int window, int press, int result) {
    u32 button;
    bool isOne;
    GetPad(slot, &button, &isOne);
    portDojoTeamJudged(isTimed, window, press, button == hid::PAD_B ? 'B' : 'A', result);
}
int teamHostIsFast(void) { return portGameplus("ac_fast_timing") != 0; }
int teamHostGetSimplifier(int index) {
    const BTLUNIT* const unit = FindUnit(index);
    return unit != nullptr ? unit->m_BadgeAcEasy : 0;
}
int teamHostGetJumpman(int index) {
    const BTLUNIT* const unit = FindUnit(index);
    return unit != nullptr ? unit->m_BadgeJumpOnly : 0;
}
int teamHostGetHammerman(int index) {
    const BTLUNIT* const unit = FindUnit(index);
    return unit != nullptr ? unit->m_BadgeHammerOnly : 0;
}
int teamHostGetBoots(void) { return pouch::g_PouchData->bootsLv; }
int teamHostGetHammer(void) { return pouch::g_PouchData->hammerLv; }
int teamHostGetRank(int index) {
    const BTLUNIT* const unit = FindUnit(index);
    return unit != nullptr ? pm64HostRank(g_BattleWork->getPartyId(unit->m_Kind)) : 0;
}
int teamHostCanAct(int index) { return CanJoin(FindUnit(index)); }

void teamHostPose(int index, const char* name, int type) {
    if (BTLUNIT* const unit = FindUnit(index)) {
        if (name != nullptr) {
            unit->changePose(name);
        } else {
            unit->changePoseType(type + (POSETYPE_NORMAL - 28));  // (five more kinds come before them here)
        }
    }
}
void teamHostAlpha(int index, int alpha) {
    BTLUNIT* const unit = FindUnit(index);
    if (unit != nullptr && unit->getBodyParts() != nullptr) {
        unit->getBodyParts()->m_Alpha = static_cast<u8>(alpha);
    }
}
void teamHostFreeze(int index, int part, int isOn) {
    BTLUNIT* const unit = FindUnit(index);
    if (unit::UNITPARTS* const parts = unit != nullptr ? unit->getParts(part) : nullptr) {
        parts->m_MotionSpeed = isOn ? 0.0f : 1.0f;
    }
}
int teamHostWouldCounter(int attacker, int target, int part, const void* weapon) {
    BTLUNIT* const from = FindUnit(attacker);
    BTLUNIT* const unit = FindUnit(target);
    unit::UNITPARTS* const parts = unit != nullptr ? unit->getParts(part) : nullptr;
    const WEAPON* const own = gc_scripts::GetWeapon(weapon);
    if (from == nullptr || parts == nullptr || own == nullptr) {
        return 0;
    }
    CounterWork work = {};
    work.m_AttackHits = true;
    u32 flags = BTL_CODE_FLAG_LASTATTACK;
    BattleCheckCounter(&work, from, unit, parts, const_cast<WEAPON*>(own), &flags);
    return !work.m_AttackHits;
}

void teamHostStylish(int index, int rate, int isShown) {
    const BTLUNIT* const unit = FindUnit(index);
    const WEAPON* const jump = data::GetWeapon("MARIO_WEAPON_NORMAL_JUMP");
    AudienceWork* const crowd = g_BattleWork != nullptr ? g_BattleWork->m_Audience : nullptr;
    if (unit == nullptr || jump == nullptr || crowd == nullptr) {
        return;
    }
    // As for the Stylish moves of the game's own attacks.
    crowd->m_ApInfoReport.m_AcrobatRate = jump->m_AcrobatRate * rate;
    crowd->m_ApInfoReport.m_AcrobatBonus = jump->m_AcrobatBonus;
    crowd->m_ApInfoReport.m_Count = jump->m_AcrobatCount;
    crowd->joy(0, 100, 0, 1);
    crowd->soundCheer();
    crowd->m_ActReactionNum = std::min(crowd->m_ActReactionNum + 1, 5);
    crowd->m_BaseFlags |= audience::BATTLE_AUDIENCEBASE_FLAG_ACROBAT_GOOD;
    if (isShown) {
        const math::Vec3& at = unit->m_Position;
        g_BattleWork->m_UIManager->getUI<::wld::btl::ui::UIAC>()->showSuccess(BTL_PRIZELV_ACROBAT, std::min(at.get_x() + static_cast<f32>(unit->m_Width / 2), 150.0f),
                                                                              at.get_y() + static_cast<f32>(unit->m_Height), at.get_z());
    }
}
void teamHostRating(int level, float x, float y, float z, int slot) {
    if (slot >= 0) {
        // At the top of the picture: where on the stage that is, from two places' pictures.
        pce::hud::Point a, b;
        if (pce::hud::ProjectBattle(math::Vec3(0.0f, 0.0f, 0.0f), &a) && pce::hud::ProjectBattle(math::Vec3(100.0f, 100.0f, 0.0f), &b) &&
            fabsf(b.x - a.x) > 1.0f && fabsf(b.y - a.y) > 1.0f) {
            const f32 across = slot == 1 ? 0.67f : slot == 2 ? 0.28f : 0.5f;
            x = (pce::hud::WIDTH * across - a.x) / (b.x - a.x) * 100.0f;
            y = (330.0f - a.y) / (b.y - a.y) * 100.0f;
            z = 0.0f;
        }
    }
    g_BattleWork->m_UIManager->getUI<::wld::btl::ui::UIAC>()->showSuccess(level, x, y, z);
}
int teamHostIsInView(float x, float y, float z) {
    pce::hud::Point place;
    return pce::hud::ProjectBattle(math::Vec3(x, y, z), &place) && place.x > pce::hud::WIDTH * 0.075f && place.x < pce::hud::WIDTH * 0.925f;
}
void teamHostFlame(float x, float y, float z, float scale) { pm64HostEffect("Eff_MAR_BTL_Skill_Fire_Hit", x, y, z, scale); }
}

// ---------------------------------------------------------------------------------------------------------------------
// The game's lists
// ---------------------------------------------------------------------------------------------------------------------

/** Which of Mario's two lists has the move: what asks for nothing is with the jumps. */
static bool IsInList(int move, s32 kind) {
    return (kind == seq::ACTCLASS_HAMMER) == (teamMoveNeed(move, 0) == NEED_HAMMER);
}

void pce_DuoUnitMoves(BTLUNIT* unit) {
    if (!IsOn() || (unit != g_BattleWork->getMario() && !pce::brothers::IsLuigi(unit))) {
        return;
    }
    // With one jump or hammer only, the game takes it at once: with such a move beside it there is a list.
    for (int i = 0; i < TEAM_MOVES; i++) {
        if (!IsBros(i) && IsKnown(i, unit)) {
            g_BattleWork->m_BattleFlags &= ~(IsInList(i, seq::ACTCLASS_HAMMER) ? BATTLEFLAG_COMMAND_SHORTCUT_HAMMER : BATTLEFLAG_COMMAND_SHORTCUT_JUMP);
        }
    }
}

static bool IsHero(const BTLUNIT* unit) { return unit == g_BattleWork->getMario() || pce::brothers::IsLuigi(unit); }
static bool IsLesson() {
    return (g_BattleWork->m_BattleFlags & (BATTLEFLAG_BADGE_SWITCH | BATTLEFLAG_LECTURE_JUMP | BATTLEFLAG_LECTURE_HAMMER | BATTLEFLAG_LECTURE_FREE)) != 0;
}

const char* pce_GetBrosEntry(BTLUNIT* unit) {
    if (!IsOn() || IsLesson() || !IsHero(unit)) {
        return nullptr;
    }
    for (int i = 0; i < TEAM_MOVES; i++) {
        if (IsBros(i) && IsKnown(i, unit) && gc_scripts::GetWeapon(teamMoveWeapon(i)) != nullptr) {
            static const char s_Label[] = "PCE_BROS_ENTRY";
            pce::features::SetText(s_Label, pce::paper_cut::ToGameText(portTr("Bros.")));
            return s_Label;
        }
    }
    return nullptr;
}

s32 pce_AddDuoMoves(CommandWork* command, BTLUNIT* unit, s32 kind, s32 count) {
    const bool isHeroList = kind == seq::ACTCLASS_JUMP || kind == seq::ACTCLASS_HAMMER;
    const bool isHero = IsHero(unit);
    const bool isBrosList = kind == seq::ACTCLASS_PARTY_TECH && isHero;
    if ((!isHeroList && kind != seq::ACTCLASS_PARTY_TECH) || !IsOn() || IsLesson() || (isHeroList ? !isHero : !isHero && unit != GetPartner())) {
        return count;
    }
    const s32 room = sizeof(command->m_Weapons) / sizeof(command->m_Weapons[0]);
    for (int i = 0; i < TEAM_MOVES && count < room; i++) {
        if (IsBros(i) != isBrosList || (isHeroList && !IsInList(i, kind)) || !IsKnown(i, unit)) {
            continue;
        }
        const WEAPON* const weapon = gc_scripts::GetWeapon(teamMoveWeapon(i));
        if (weapon == nullptr) {
            continue;
        }
        SetTexts(i, *weapon, IsOnePlayer(unit, GetOther(i, unit)));
        int rank = 0;
        static const char* const PARTNERS[8] = {nullptr, "PARTY_WEAPON_PKR_NORMAL_JUMP", "PARTY_WEAPON_PNK_NORMAL_ATTACK", "PARTY_WEAPON_PBM_NORMAL",
                                                "PARTY_WEAPON_PYS_NORMAL", "PARTY_WEAPON_PWD_NORMAL", "PARTY_WEAPON_PTR_NORMAL", "PARTY_WEAPON_PCR_NORMAL_L"};
        const WEAPON* const like = data::GetWeapon(!IsBros(i) ? PARTNERS[teamMoveParty(i, &rank)] : IsInList(i, seq::ACTCLASS_HAMMER) ? "MARIO_WEAPON_NORMAL_HAMMER" : "MARIO_WEAPON_NORMAL_JUMP");
        CommandWeapon& entry = command->m_Weapons[count++];
        entry.m_Weapon = const_cast<WEAPON*>(weapon);
        entry.m_ItemIndex = -1;
        strcpy(entry.m_ItemId, "ITEM_NULL");
        strcpy(entry.m_Name, weapon->m_MsgName);
        entry.m_Icon = like != nullptr ? like->m_Icon : weapon->m_Icon;
        entry.m_Enable = false;
        entry.m_Disable = 0;
    }
    return count;
}

bool pce_CanPlayDuoMove(BTLUNIT* unit, const WEAPON* weapon) {
    if (pce_IsMarioGuard(unit, weapon)) {
        return false;
    }
    const int move = GetMove(weapon);
    if (move < 0) {
        return true;
    }
    const BTLUNIT* const other = GetOther(move, unit);
    if (!CanJoin(other)) {
        return false;
    }
    // Of a partner's move the first part is always Mario's, whoever picks it.
    const bool isSwapped = !IsBros(move) && unit != g_BattleWork->getMario();
    return CanPlay(isSwapped ? other : unit, teamMoveNeed(move, 0)) && CanPlay(isSwapped ? unit : other, teamMoveNeed(move, 1));
}

namespace {
const s32 ERROR_DUO = 101, ERROR_BROS = 102, ERROR_GUARD = 103;
}  // namespace

s32 pce_GetDuoMoveError(const WEAPON* weapon) {
    const int move = GetMove(weapon);
    return move < 0 ? ERROR_GUARD : IsBros(move) ? ERROR_BROS : ERROR_DUO;
}

const char* pce_GetCommandError(s32 error, const char* own) {
    if (error != ERROR_DUO && error != ERROR_BROS && error != ERROR_GUARD) {
        return own;
    }
    static const char s_Label[] = "PCE_TEAM_MOVE_BUSY";
    pce::features::SetText(s_Label, pce::paper_cut::ToGameText(portTrMessage(
                                        error == ERROR_GUARD  ? "Only Mario's partner can."
                                        : error == ERROR_BROS ? "A Bros. Attack needs both brothers\nstill to have their move."
                                                            : "A duo move needs Mario and the\npartner both still to have their move.")));
    return s_Label;
}

bool pce_PlayDuoMove(BTLUNIT*) { return false; }  // (they are scripts)

bool pce_AreDuoMovesOn() { return IsOn(); }
bool pce_IsDuoMovePlaying() { return teamMoveNow() >= 0; }
