// Versus battles: player 1 has Mario's side, player 2 or the computer Luigi's. Here are the bouts, their rules, what each side
// begins with and what the picture says of it all. How the game comes to have two sides of players is in sides.h, what they
// bring along in loadouts.h, and how the computer plays in computer.h.
//
// The scripts of the two modes ask: Begin, then NextBout before each bout and EndBout after it, HasResult, End.

#include <stdio.h>

#include <algorithm>
#include <string>

#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "battle_ui/battle_ui.h"
#include "computer.h"
#include "coop/coop.h"
#include "encore/versus.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "loadouts.h"
#include "online/mode_battle.h"
#include "online/online.h"
#include "paper_cut/online_versus.h"
#include "port/crowd.h"
#include "port/playbill.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/versus.h"
#include "port/versus_rules.h"
#include "pouch/pouch.h"
#include "sides.h"
#include "together.h"
#include "tool_kit/tools.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

bool pce_IsBattleStopped();  // features/battle_kit/battle_kit.cpp

namespace {

using namespace wld::btl;
using unit::BTLUNIT;
using pce::hud::GetText;
using pce::hud::ToText;
using namespace pce::versus;

const int RIVAL_PLAYER = 1;  // player 2

// The crowd's meter (Paper Cut's numbers): a turn that pleases it fills it by a quarter of the star power won, one that gives none
// takes 8. Full: a star for this side; empty: half of one for the other.
const int CROWD_FULL = 100, CROWD_AFTER_FULL = 70, CROWD_AFTER_EMPTY = 25, CROWD_DULL = 8, CROWD_SHARE = 4;
const s32 STAR = 100;

const f32 FRAMES_A_SECOND = 60.0f;
const int LAST_SECONDS = 5;  // red from here on

// Paper Cut's numbers, as in the set-up (port/versus.h).
enum Format {
    FORMAT_ONE = PORT_VERSUS_FORMAT_ONE,
    FORMAT_BEST_OF_3 = PORT_VERSUS_FORMAT_BO3,
    FORMAT_BEST_OF_5 = PORT_VERSUS_FORMAT_BO5,
    FORMAT_WINNER_STAYS = PORT_VERSUS_FORMAT_KING,
    FORMAT_ROUND_ROBIN = PORT_VERSUS_FORMAT_ROBIN
};
/** What the card says, in Paper Cut's words and the menu's language. */
std::u16string GetCardText(int card) { return pce::features::ToWide(portTr(portVersusCardNote(card))); }

/** The name of a player of the night, as typed on the form or by number. */
std::u16string GetEntrant(int entrant) {
    char name[PORT_VERSUS_NAME + 16];
    portVersusEntrantName(entrant, name, sizeof(name), 0);
    return pce::features::ToWide(name);
}

struct Match {
    bool isOn = false;
    int format = FORMAT_ONE;
    int bout = 0;  // the one that is on, from 1
    bool isOver = false;
    bool isAbandoned = false;  // the others of the room are gone
    int skill = -1;  // of the computer that has the other side; -1: player 2 has it
    int rung = 0;    // of the ladder; 0: no ladder
    int stage = 0;
    int wins[2] = {};      // of the sides: Mario's, Luigi's
    int lastWinner = -1;   // a side
    int card = PORT_VERSUS_CARD_NONE;
    int seats[2] = {0, 1};  // a night: who sits at which side
    s32 starPower[2] = {};  // as each side's last turn was over
};
Match s_Match;

f32 s_CommandFrames = 0.0f;  // that the command being chosen has taken
s32 s_CommandUnit = -1;

bool IsNight() { return s_Match.format == FORMAT_WINNER_STAYS || s_Match.format == FORMAT_ROUND_ROBIN; }
bool IsSet() { return s_Match.format == FORMAT_BEST_OF_3 || s_Match.format == FORMAT_BEST_OF_5; }
bool HasCrowd() { return portVersusShowdownRunning() != 0 && gPortVersusFight.rules.crowd != 0; }

/** Both sides fresh from the set-up, with what the card says on top. */
void PrepareSides(int underdog) {
    pouch::PouchData* const pouch = pouch::g_PouchData;
    PortVersusSetup& fight = gPortVersusFight;
    if (s_Match.rung > 0) {
        MakeLadderSide(s_Match.rung, &fight.side[SIDE_LUIGI]);
    }
    const char* partners[2];
    Extras extras[2];
    for (int side = 0; side < 2; side++) {
        extras[side].card = s_Match.card;
        extras[side].isUnderdog = fight.rules.underdog != 0 && underdog == side;
        partners[side] = s_Match.card == PORT_VERSUS_CARD_SOLO ? "UNITKIND_NULL" : GetFirstPartner(fight.side[side]);
    }
    MakePouch(fight.side[SIDE_LUIGI], extras[SIDE_LUIGI], pouch);
    const Belongings luigi = Copy(*pouch);
    MakePouch(fight.side[SIDE_MARIO], extras[SIDE_MARIO], pouch);
    s_Match.starPower[SIDE_MARIO] = pouch->ap;
    s_Match.starPower[SIDE_LUIGI] = luigi.ap;
    gPortVersusCrowd[0] = gPortVersusCrowd[1] = PORT_VERSUS_CROWD_START;
    s_CommandUnit = -1;
    Prepare(luigi, partners[SIDE_MARIO], partners[SIDE_LUIGI], s_Match.skill >= 0);
    ResetComputer(s_Match.skill);
}

/** The turn passes to `side`: the crowd has its say about the other's. */
void EndTurn(int side) {
    const int last = 1 - side;
    if (!s_Match.isOn || g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN || !HasCrowd()) {
        return;
    }
    int& meter = gPortVersusCrowd[last];
    const s32 gain = GetStarPower(last) - s_Match.starPower[last];
    meter += gain > 0 ? gain / CROWD_SHARE : -CROWD_DULL;
    if (meter >= CROWD_FULL) {
        meter = CROWD_AFTER_FULL;
        AddStarPower(last, STAR);
        portCrowdPushGame(PORT_CROWD_CHEER);
        fprintf(stderr, "[versus] the crowd is on its feet for side %d\n", last + 1);
    } else if (meter <= 0) {
        meter = CROWD_AFTER_EMPTY;
        AddStarPower(side, STAR / 2);
        portCrowdPushGame(PORT_CROWD_LEAVE);
        fprintf(stderr, "[versus] the crowd turns away from side %d\n", last + 1);
    }
    s_Match.starPower[SIDE_MARIO] = GetStarPower(SIDE_MARIO);
    s_Match.starPower[SIDE_LUIGI] = GetStarPower(SIDE_LUIGI);
}
const bool s_IsTurnTold = (OnTurn(EndTurn), true);

/** The seconds left for the command that is being chosen; -1: no hurry. */
int GetSecondsLeft() {
    const int limit = s_Match.isOn ? gPortVersusFight.rules.turnTimer : 0;
    if (limit <= 0 || s_CommandUnit < 0 || !IsHere(GetActingSide()) || !pce::coop::IsChoosingCommand()) {
        return -1;
    }
    return std::max(limit - static_cast<int>(s_CommandFrames / FRAMES_A_SECOND), 0);
}

void Forget() {
    together::End();
    s_Match = Match();
    Finish();
    pce::coop::LendEnemies(0);
}

pce::hud::Updater s_Updater([] {
    if (s_Match.isOn && !pce::features::IsModeOn()) {
        Forget();  // left in another way, such as a return to the title
    } else if (s_Match.isOn && !s_Match.isAbandoned && pce::online::IsModeBattleAbandoned()) {
        s_Match.isAbandoned = true;
        pce::tools::Notify(pce::features::ToWide(portTr("The other player's game is out of reach.")));
        EndBattle(IsHere(SIDE_LUIGI) ? SIDE_LUIGI : SIDE_MARIO);
    }
});

// The score, the card, the crowd and the time: under the bar and to the right of the waiting side's, left of the slots.
const f32 BOARD_X = 1400.0f, BOARD_Y = 128.0f;

pce::hud::Updater s_Shows([] {
    static pce::battle_ui::Marks s_Strips("Battle_TargetName");
    static pce::battle_ui::Mark s_Time("Battle_Txt_AttackJudge");
    if (!s_Match.isOn || !pce::hud::IsInBattle() || !HasSides()) {
        return;
    }
    size_t count = 0;
    const auto add = [&](const std::u16string& text) {
        const f32 y = BOARD_Y + 52.0f * static_cast<f32>(count);
        pce::battle_ui::SetStrip(s_Strips.get(count++), {BOARD_X, y}, 220.0f, 0.9f, text, false);
    };
    if (IsSet()) {
        add(GetText("VERSUS_SCORE", {ToText(s_Match.wins[0]), ToText(s_Match.wins[1])}));
    } else if (IsNight()) {
        add(GetText("VERSUS_SCORE", {GetEntrant(s_Match.seats[0]), GetEntrant(s_Match.seats[1])}));
    } else if (s_Match.rung > 0) {
        add(GetText("VERSUS_RUNG", {ToText(s_Match.rung)}));
    }
    if (s_Match.card != PORT_VERSUS_CARD_NONE) {
        add(pce::features::ToWide(portTr(portVersusCardName(s_Match.card))));
    }
    if (HasCrowd()) {
        add(GetText("VERSUS_CROWD", {ToText(gPortVersusCrowd[0]), ToText(gPortVersusCrowd[1])}));
    }
    const int left = GetSecondsLeft();
    if (left >= 0) {
        pce::battle_ui::SetWord(s_Time, {BOARD_X, BOARD_Y + 30.0f + 52.0f * static_cast<f32>(count)}, 0.7f, ToText(left),
                                left <= LAST_SECONDS ? pce::battle_ui::WORD_RED : pce::battle_ui::WORD_BLUE);
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "versus"
// ---------------------------------------------------------------------------------------------------------------------

/** False: there is nobody for the other side. */
bool Begin(bool isShowdown) {
    as::Context::current()->done();
    s_Match = Match();
    if (!pce::paper_cut::BeginVersus(isShowdown)) {
        return false;
    }
    const bool isRooms = together::Begin();
    s_Match.skill = isRooms ? -1 : pce::paper_cut::GetVersusSkill();
    if (!isRooms && s_Match.skill < 0 && !pce::coop::IsPlaying(RIVAL_PLAYER)) {
        return false;
    }
    s_Match.isOn = true;
    s_Match.format = isShowdown ? portVersusSetup()->rules.format : FORMAT_ONE;
    // Nobody has the enemies: Luigi's side is one of players, with the menus of players.
    pce::coop::LendEnemies(pce::coop::NOBODY);
    return true;
}

/** False: a room's next bout isn't settled yet. */
bool IsBoutKnown() {
    as::Context::current()->done();
    return !s_Match.isOn || s_Match.isOver || !together::IsOn() || together::IsBoutKnown();
}

/** Makes the next bout ready. False: there is none. */
bool NextBout() {
    as::Context::current()->done();
    if (!s_Match.isOn || s_Match.isOver) {
        return false;
    }
    pce::paper_cut::VersusBout bout = pce::paper_cut::GetVersusBout();
    if (together::IsOn() && !together::TakeBout(&bout)) {
        s_Match.isOver = true;
        return false;
    }
    s_Match.bout = bout.number;
    s_Match.rung = pce::paper_cut::GetVersusRung();
    s_Match.skill = together::IsOn() ? -1 : pce::paper_cut::GetVersusSkill();
    s_Match.seats[0] = bout.seats[0];
    s_Match.seats[1] = bout.seats[1];
    s_Match.card = bout.card;
    s_Match.stage = bout.stage;
    PrepareSides(bout.underdog);
    if (together::IsOn()) {
        const int seat = pce::online::GetRoom().getSeat();
        SetOnline(seat == together::GetSeat(SIDE_MARIO) ? SIDE_MARIO : seat == together::GetSeat(SIDE_LUIGI) ? SIDE_LUIGI : -1);
    }
    return true;
}

as::string GetBattle() {
    as::Context::current()->done();
    return as::string(GetStageBattle(s_Match.stage));
}

void EndBout(bool isWon) {
    as::Context::current()->done();
    const int winner = isWon ? SIDE_MARIO : SIDE_LUIGI;
    Finish();
    if (s_Match.isAbandoned) {
        s_Match.isOver = true;  // (nobody won that)
        return;
    }
    s_Match.wins[winner]++;
    s_Match.lastWinner = winner;
    // What the Playbill pays: a match played, and a win when a player had it and not the computer.
    portModePlayed(PB_VERSUS);
    portModeGoal(PB_VERSUS, "played");
    if (winner == SIDE_MARIO || s_Match.skill < 0) {
        portModeGoal(PB_VERSUS, "won");
    }
    fprintf(stderr, "[versus] bout %d: side %d wins, %d to %d\n", s_Match.bout, winner + 1, s_Match.wins[0], s_Match.wins[1]);
    // Who is next, whether the set or night is decided, and the record: Paper Cut's rules.
    s_Match.isOver = !pce::paper_cut::EndVersusBout(winner);
}

/** The battle doesn't exist. */
void Stop() {
    as::Context::current()->done();
    Forget();
}

bool HasResult() {
    as::Context::current()->done();
    // A set and a night have the results page instead (online_versus.cpp).
    return s_Match.isOn && s_Match.isOver && !s_Match.isAbandoned && s_Match.lastWinner >= 0 && !IsSet() && !IsNight();
}

/** What is said before the bout, and at the end. */
void SetTexts() {
    using pce::features::SetText;
    as::Context::current()->done();
    const std::u16string card = GetCardText(s_Match.card);
    const std::u16string bout = ToText(s_Match.bout);
    if (IsNight()) {
        SetText("VERSUS_BOUT", GetText("VERSUS_NIGHT_BOUT", {bout, GetEntrant(s_Match.seats[0]), GetEntrant(s_Match.seats[1]), card}));
        return;
    }
    if (IsSet()) {
        SetText("VERSUS_BOUT", GetText("VERSUS_SET_BOUT", {bout, ToText(s_Match.wins[0]), ToText(s_Match.wins[1]), card}));
        return;
    }
    if (s_Match.rung > 0) {
        int best = 0, last = 0;
        portVersusLadder(&best, &last);
        SetText("VERSUS_BOUT", GetText("VERSUS_LADDER_BOUT", {ToText(s_Match.rung), ToText(gPortVersusFight.side[SIDE_LUIGI].level)}));
        SetText("VERSUS_RESULT", GetText("VERSUS_LADDER_RESULT", {ToText(s_Match.rung - 1), ToText(best)}));
        return;
    }
    const PortVersusSide* const sides = gPortVersusFight.side;
    std::u16string text = GetText(s_Match.skill < 0 ? "VERSUS_ONE_BOUT" : "VERSUS_COMPUTER_BOUT",
                                  {ToText(sides[SIDE_MARIO].level), ToText(sides[SIDE_LUIGI].level)});
    if (s_Match.card != PORT_VERSUS_CARD_NONE) {
        text += u"\n" + card;
    }
    SetText("VERSUS_BOUT", text);
    SetText("VERSUS_RESULT", GetText(s_Match.lastWinner == SIDE_MARIO ? "VERSUS_WON_HERO" : "VERSUS_WON_RIVAL"));
}

void End() {
    as::Context::current()->done();
    Forget();
}

as::RegisterNamespace s_Namespace("versus");
as::RegisterGlobalFunction s_Begin("versus", asFUNCTION(Begin), "bool Begin(bool is_showdown)");
as::RegisterGlobalFunction s_IsBoutKnown("versus", asFUNCTION(IsBoutKnown), "bool IsBoutKnown()");
as::RegisterGlobalFunction s_NextBout("versus", asFUNCTION(NextBout), "bool NextBout()");
as::RegisterGlobalFunction s_GetBattle("versus", asFUNCTION(GetBattle), "string GetBattle()");
as::RegisterGlobalFunction s_EndBout("versus", asFUNCTION(EndBout), "void EndBout(bool is_won)");
as::RegisterGlobalFunction s_Stop("versus", asFUNCTION(Stop), "void Stop()");
as::RegisterGlobalFunction s_HasResult("versus", asFUNCTION(HasResult), "bool HasResult()");
as::RegisterGlobalFunction s_SetTexts("versus", asFUNCTION(SetTexts), "void SetTexts()");
as::RegisterGlobalFunction s_End("versus", asFUNCTION(End), "void End()");

}  // namespace

void pce_VersusCommand(CommandWork* command, BTLUNIT* unit) {
    if (unit != nullptr && pce_IsBattleStopped() && portStateSyncOn() == 0 && command->m_State != COMMAND_STATE_START &&
        command->m_State != COMMAND_STATE_DECIDED) {
        // The game ends a stopped battle after an action. A menu that is open would keep it waiting for one.
        Decide(command, seq::ACT_OPERATION_NO_ACT);
        return;
    }
    if (!s_Match.isOn || !HasSides() || unit == nullptr) {
        return;
    }
    if (command->m_State == COMMAND_STATE_START) {
        s_CommandUnit = unit->m_Id;
        s_CommandFrames = 0.0f;
    }
    if (IsComputers(GetActingSide())) {
        ChooseCommand(command, unit);
        return;
    }
    if (!IsHere(GetActingSide())) {
        return;
    }
    const int limit = gPortVersusFight.rules.turnTimer;
    s_CommandFrames += pouch::g_PouchData->fieldTimeStep;
    if (limit > 0 && command->m_State != COMMAND_STATE_START && command->m_State != COMMAND_STATE_DECIDED &&
        s_CommandFrames >= static_cast<f32>(limit) * FRAMES_A_SECOND) {
        fprintf(stderr, "[versus] time's up for side %d\n", GetActingSide() + 1);
        s_CommandFrames = 0.0f;
        Decide(command, seq::ACT_OPERATION_NO_ACT);
    }
}

void pce_VersusGuard(const BTLUNIT* attacker, BTLUNIT* target, data::WEAPON* weapon) {
    if (!HasSides()) {
        return;
    }
    // An enemy's script asks for the guard before each hit; the players' own never had to.
    ACWork* const ac = g_BattleWork->m_AC;
    const int side = GetSideOf(target);
    if (attacker == nullptr || side < 0 || GetSideOf(attacker) == side) {
        ac->m_ResultACDefence = 0;
        return;
    }
    if (IsComputers(side)) {
        ac->m_ResultACDefence = target->canAct() && weapon != nullptr ? DrawGuard() : 0;
        return;
    }
    const ACGuardInput input = ac->m_GuardInput;
    const s32 successes = ac->m_AutoSuccessCount;  // (the attacker's)
    ac->m_AutoSuccessCount = 0;
    BattleActionCommandCheckDefence(ac, target, weapon);
    ac->m_AutoSuccessCount = successes;
    ac->m_GuardInput = input;
}

int pce_VersusPlaysCommand() {
    return HasSides() && pce::coop::IsInTurn() && IsComputers(GetActingSide()) ? (IsCommandGood() ? 1 : 0) : -1;
}

s32 pce_VersusStopTurns(const BTLUNIT* attacker, s32 turns) {
    // Luigi's side moves last: the first of the turns would be over before the other side could have used it.
    return turns > 0 && GetSideOf(attacker) == SIDE_LUIGI ? turns + 1 : turns;
}

bool pce_VersusHasRightTurn() { return HasSides() && GetActingSide() == SIDE_LUIGI; }

bool pce_VersusResists(const BTLUNIT* unit, s32 status) {
    return HasSides() && unit != nullptr && (status == STATUS_TERROR || status == STATUS_BLOW);
}

const char* const pce_VERSUS_SHOWSTOPPER = "pce_GetShowstopperPower";

void pce_VersusShowstopper(data::WEAPON* weapon, s32 rate) {
    // The weapon is the game's own and outlives the fight: what is changed is put back in the next battle without the rule.
    static const char* s_Function = nullptr;
    static u32 s_Flags = 0;
    static bool s_IsChanged = false;
    if (portVersusShowstopperSoft()) {
        if (!s_IsChanged) {
            s_IsChanged = true;
            s_Function = weapon->m_DamageFunction;
            s_Flags = weapon->m_SpecialFlags;
        }
        weapon->m_DamageFunction = pce_VERSUS_SHOWSTOPPER;
        weapon->m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
        weapon->m_RawPower[0] = rate;
        weapon->m_KillRate = 0;
    } else if (s_IsChanged) {
        s_IsChanged = false;
        weapon->m_DamageFunction = s_Function;
        weapon->m_SpecialFlags = s_Flags;
        weapon->m_RawPower[0] = 0;
    }
}

s32 pce_GetShowstopperPower(BTLUNIT*, data::WEAPON* weapon, BTLUNIT* target, unit::UNITPARTS*) {
    // A sixth to a third of the HP, rounded up.
    return (target->m_MaxHp * static_cast<s32>(weapon->m_RawPower[0]) + 299) / 300;
}

extern "C" {

int portVersusSide(void) { return HasSides() ? GetActingSide() : SIDE_MARIO; }
int portVersusTimeLeft(void) { return GetSecondsLeft(); }
int portVersusShowstopperSoft(void) { return HasSides() && gPortVersusFight.rules.showstopperKo == 0 ? 1 : 0; }

}  // extern "C"
