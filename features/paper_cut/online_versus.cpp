// Paper Cut's page of the versus fight and the Glitz Pit Showdown (port/versus.h) over this game's (features/versus,
// features/showdown). The set-up's file, the formats, the order of the bouts, the cards and the record are Paper Cut's own
// code (versus_rules_aurora.c); here are the start and what this game has of it.
#include "online_versus.h"

#include <stdio.h>

#include <algorithm>
#include <string>

#include "coop/coop.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/versus.h"
#include "port/versus_rules.h"
#include "versus/together.h"

namespace {

const int RIVAL_PLAYER = 1;  // player 2, as in features/versus
const int ASK_FRAMES = 3600;  // the mode begins once Mario can walk; after a minute it won't any more

int s_AskedFrames = 0;  // left for the start that was asked for
bool s_IsOn = false;    // a mode of ours runs
int s_Winner = -1;

// The ladder: one fight after another against the computer until Mario falls, each a rung higher.
bool s_IsLadderAsked = false;
int s_Rung = 0;       // the one being fought; 0: no ladder
int s_LastRungs = -1; // the last ladder's rungs won
int s_BestRungs = -1; // the most so far; -1: not read yet

std::string GetLadderPath() { return std::string(portSettingsUserPath()) + "/versus_ladder.txt"; }

int GetBestRungs() {
    if (s_BestRungs < 0) {
        s_BestRungs = 0;
        if (FILE* const file = portFopen(GetLadderPath().c_str(), "r")) {
            if (fscanf(file, "best=%d", &s_BestRungs) != 1 || s_BestRungs < 0) {
                s_BestRungs = 0;
            }
            fclose(file);
        }
    }
    return s_BestRungs;
}

void KeepRungs(int won) {
    if (won <= GetBestRungs()) {
        return;
    }
    s_BestRungs = won;
    const std::string path = GetLadderPath();
    if (FILE* const file = portFileWriteOpen(path.c_str(), "w")) {
        fprintf(file, "best=%d\n", won);
        portFileWriteClose(file, path.c_str());
    }
}

void EndLadder() {
    if (s_Rung > 0) {
        s_LastRungs = s_Rung - 1;
        s_Rung = 0;
    }
}

/** A night is for players who take turns; the computer has the other side in a fight or a set. */
bool IsAgainstComputer() {
    const PortVersusSetup& setup = *portVersusSetup();
    return setup.side[1].controller == PORT_VERSUS_COMPUTER && !(portVersusShowdownOn() && portVersusNightFormat(setup.rules.format));
}

/** Null, or why no fight of any kind can start now. */
const char* GetHindrance() {
    if (portReplayActive()) {
        return "Not during a replay.";
    }
    if (s_IsOn || s_AskedFrames > 0) {
        return "A versus fight is on already.";
    }
    if (!pce::features::IsInGame() || pce::features::IsModeOn() || pce_IsBattleOn()) {
        return "Start it in the field, with a file loaded.";
    }
    return nullptr;
}

/** The mode can be played: its feature is ready (framework/ready.h). */
bool HasMode(const char* id) {
    const pce::features::Package* package = pce::features::FindPackage(id);
    return package != nullptr && !package->modeScript.empty();
}

bool s_IsCardDue = false;  // the results of a set or a night, once the player's own file is back
int s_CardCrowd[2] = {};

int ActOnCard(unsigned action) {
    if (action != PORT_RESULTS_RETRY && action != PORT_RESULTS_NEXT) {
        return 0;
    }
    if (action == PORT_RESULTS_NEXT) {
        portVersusSwapSides();
    }
    const char* why = nullptr;
    if (portVersusStart(&why) == 0) {
        pce::game_ui::Notice(pce::features::ToWide(portTr(why)));
    }
    return 1;
}

/** Paper Cut's card of the Showdown (showdownCard in its versus_aurora.c), at the end: who won, each bout, and once more. */
void ShowCard() {
    const PortVersusShow& show = gPortVersusShow;
    const bool isNight = portVersusNightFormat(show.format) != 0;
    char line[160], name[PORT_VERSUS_NAME + 16];
    portResultsBegin(isNight ? "versus.night" : "versus.set", "Glitz Pit Showdown", PORT_RESULTS_WON, PORT_RESULTS_NO_RECORDS);
    if (isNight) {
        portVersusEntrantName(show.champion, name, sizeof(name), 0);
        snprintf(line, sizeof(line), "%s %s", portTr("The night's champion:"), name);
    } else {
        snprintf(line, sizeof(line), "%s %d - %d", portTr(show.champion != 0 ? "Luigi's side took the set:" : "Mario's side took the set:"),
                 show.sideWins[0], show.sideWins[1]);
    }
    portResultsSubtitle(line);
    for (int i = 0; i < show.bout && i < PORT_VERSUS_NIGHT_MAX; i++) {
        const int winner = show.boutWinner[i] != 0 ? 1 : 0;
        snprintf(line, sizeof(line), "%s %d", portTr("Bout"), i + 1);
        portResultsSplit(line, 0, 1);
        if (show.boutSeat[i][0] >= 0) {
            portVersusEntrantName(show.boutSeat[i][winner], name, sizeof(name), 0);
        } else {
            snprintf(name, sizeof(name), "%s", portTr(winner != 0 ? "Luigi" : "Mario"));
        }
        if (show.boutCard[i] != PORT_VERSUS_CARD_NONE) {
            snprintf(line, sizeof(line), "%s, %s", name, portTr(portVersusCardName(show.boutCard[i])));
            portResultsSplitNote(line);
        } else {
            portResultsSplitNote(name);
        }
    }
    if (isNight) {
        for (int i = 0; i < gPortVersusFight.rules.entrants; i++) {
            portVersusEntrantName(i, name, sizeof(name), 0);
            portResultsStatInt(name, show.wins[i], PORT_RESULTS_PLAIN);
        }
    } else if (gPortVersusFight.rules.crowd != 0) {
        snprintf(line, sizeof(line), "%d - %d", s_CardCrowd[0], s_CardCrowd[1]);
        portResultsStat("Crowd", line);
    }
    if (portStateSyncOn() != 0) {
        portResultsActions(PORT_RESULTS_LEAVE, nullptr);  // (each game shows its own; the next start is the host's)
    } else {
        portResultsRetryLabel("Rematch");
        portResultsNextLabel("Swap sides");
        portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_LEAVE | (isNight ? 0u : static_cast<unsigned>(PORT_RESULTS_NEXT)), ActOnCard);
    }
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

pce::features::EachFrame s_Frame([] {
    if (s_IsCardDue && !s_IsOn && pce::features::IsFieldFree() && !pce::features::IsModeOn()) {
        s_IsCardDue = false;
        ShowCard();
    }
    s_IsCardDue = s_IsCardDue && pce::features::IsInGame();
    if (s_IsOn && !pce::features::IsModeOn()) {
        s_IsOn = false;
        EndLadder();
        if (portVersusShowdownRunning()) {
            portVersusShowStop("left");
        }
    }
    s_AskedFrames = s_AskedFrames > 0 && !pce::features::IsModeOn() && pce::features::IsInGame() ? s_AskedFrames - 1 : 0;
});

}  // namespace

namespace pce {
namespace paper_cut {

bool RequestVersus(bool isShowdown) {
    const char* const mode = isShowdown ? "showdown" : "versus";
    if (GetHindrance() != nullptr || !HasMode(mode)) {
        return false;
    }
    s_IsLadderAsked = false;
    pce::features::RequestMode(mode);
    s_AskedFrames = ASK_FRAMES;
    return true;
}

bool BeginVersus(bool isShowdown) {
    s_AskedFrames = 0;
    s_IsCardDue = false;
    s_Winner = -1;
    gPortVersusFight = *portVersusSetup();
    s_Rung = s_IsLadderAsked && !isShowdown ? 1 : 0;
    s_IsLadderAsked = false;
    if (!isShowdown) {
        portVersusShowStop("one fight instead");
    } else {
        const char* why = "";
        if (!portVersusShowBegin(&why)) {
            fprintf(stderr, "[versus] %s\n", why);
            return false;
        }
    }
    s_IsOn = true;
    return true;
}

VersusBout GetVersusBout() {
    if (s_Rung > 0) {
        return {s_Rung, {-1, -1}, PORT_VERSUS_CARD_NONE, -1, (gPortVersusFight.rules.stage + s_Rung - 1) % PORT_VERSUS_STAGES};
    }
    PortVersusShow& show = gPortVersusShow;
    if (!show.running) {
        return {1, {-1, -1}, PORT_VERSUS_CARD_NONE, -1, gPortVersusFight.rules.stage};  // one fight has no cards, and nobody lost before
    }
    show.card = portVersusDrawCard();
    fprintf(stderr, "[versus] bout %d: %s\n", show.bout, portVersusCardName(show.card));
    return {show.bout, {show.seat[0], show.seat[1]}, show.card, show.underdog, show.stage};
}

bool EndVersusBout(int winner) {
    s_Winner = winner != 0 ? 1 : 0;
    if (s_Rung > 0) {
        if (winner != 0) {
            fprintf(stderr, "[versus] ladder: falls on rung %d\n", s_Rung);
            EndLadder();
            return false;
        }
        KeepRungs(s_Rung);
        s_Rung++;
        return true;
    }
    if (portVersusShowNext(s_Winner) != 0) {
        return true;
    }
    if (gPortVersusShow.done != 0) {
        s_IsCardDue = true;
        std::copy(gPortVersusCrowd, gPortVersusCrowd + 2, s_CardCrowd);
    }
    return false;
}

int GetVersusSkill() {
    if (s_Rung > 0) {
        return s_Rung <= 2 ? PORT_VERSUS_EASY : s_Rung <= 5 ? PORT_VERSUS_NORMAL : PORT_VERSUS_HARD;
    }
    return IsAgainstComputer() ? gPortVersusFight.side[1].skill : -1;
}

int GetVersusRung() { return s_Rung; }

bool IsVersusOn() { return s_IsOn || s_AskedFrames > 0; }

}  // namespace paper_cut
}  // namespace pce

extern "C" {

int portVersusStart(const char** why) {
    if (const char* const hindrance = GetHindrance()) {
        *why = hindrance;
        return 0;
    }
    const bool isRooms = pce::versus::together::IsRoom();
    if (isRooms && pce::versus::together::GetHindrance() != nullptr) {
        *why = pce::versus::together::GetHindrance();
        return 0;
    }
    if (!isRooms && !IsAgainstComputer() && !pce::coop::IsPlaying(RIVAL_PLAYER)) {
        *why = "Player 2 has to join first: {START} on a second controller.";
        return 0;
    }
    const bool isShowdown = portVersusShowdownOn() && portVersusSetup()->rules.format != PORT_VERSUS_FORMAT_ONE;
    const char* const mode = isShowdown ? "showdown" : "versus";
    if (!HasMode(mode)) {
        *why = "This isn't in this game yet.";
        return 0;
    }
    for (int side = 0; side < 2; side++) {
        if (const char* const mistake = portVersusCheck(portVersusSetup(), side)) {
            *why = mistake;
            return 0;
        }
    }
    if (isShowdown && !portVersusShowBegin(why)) {
        return 0;  // (the rules begin anew with the mode; this is for the reason why they can't)
    }
    portVersusShowStop("asked for");
    portVersusSave();
    s_IsLadderAsked = false;
    if (isRooms) {
        pce::versus::together::Ask(isShowdown);
    }
    pce::features::RequestMode(mode);
    s_AskedFrames = ASK_FRAMES;
    return 1;
}

int portVersusWinner(void) { return s_Winner; }

int portVersusLadderStart(const char** why) {
    if (const char* const hindrance = GetHindrance()) {
        *why = hindrance;
        return 0;
    }
    if (portStateSyncOn() != 0) {
        *why = "Leave the room first.";  // the ladder is one player's
        return 0;
    }
    if (const char* const mistake = portVersusCheck(portVersusSetup(), 0)) {
        *why = mistake;
        return 0;
    }
    if (!HasMode("versus")) {
        *why = "This isn't in this game yet.";
        return 0;
    }
    portVersusShowStop("the ladder instead");
    portVersusSave();
    s_IsLadderAsked = true;
    pce::features::RequestMode("versus");
    s_AskedFrames = ASK_FRAMES;
    return 1;
}

int portVersusLadder(int* best, int* last) {
    *best = GetBestRungs();
    *last = s_LastRungs;
    return s_Rung;
}

// --- What versus_rules_aurora.c asks of a game ---

// (what the sides bring along is in features/versus/loadouts.cpp)
int portVersusHas(int) { return 1; }
int portVersusCardCan(int) { return 1; }

}  // extern "C"
