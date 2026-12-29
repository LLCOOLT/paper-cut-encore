#include "party_page.h"

#include <stdio.h>

#include <string>
#include <vector>

#include "bingo/bingo.h"
#include "coop/coop.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "game_ui/item_icon.h"
#include "online.h"
#include "paper_cut/runs_start.h"
#include "paper_cut/text_tags.h"
#include "port/modes.h"
#include "port/party.h"
#include "port/raid.h"
#include "port/tr.h"
#include "room_mode.h"
#include "tool_kit/tools.h"
#include "versus/setup.h"
#include "versus/together.h"

namespace pce {
namespace online {
namespace {

struct Game {
    const char *name, *note;
    const char* item;       // whose picture it has
    const char* (*start)();  // null, or why it can't be; it may open a page of its own
    bool isForRooms;        // it can be played in one
    bool isAlone;           // and outside of one
};

const char* StartVersus() {
    if (versus::together::IsRoom() && versus::together::GetHindrance() != nullptr) {
        return versus::together::GetHindrance();
    }
    versus::OpenSetup();
    return nullptr;
}

const char* StartRaid() {
    const char* why = nullptr;
    return portRaidStart(&why) != 0 ? nullptr : why;
}

const char* StartRush() {
    const char* why = nullptr;
    return portModeStart(PORT_MODE_BOSS_RUSH, PORT_LOADOUT_LATE, &why) != 0 ? nullptr : why;
}

const char* StartQuiz() {
    const char* why = nullptr;
    return portQuizStart(&why) != 0 ? nullptr : why;
}

const char* StartDuel() {
    const char* why = nullptr;
    return portCardsDuel(PORT_DUEL_PLAYER, &why) != 0 ? nullptr : why;
}

const char* StartBingo() {
    if (IsTogether() && GetRoomModeRefusal() != nullptr) {
        return GetRoomModeRefusal();
    }
    StartRoomBingo();
    return nullptr;
}

int s_Master = 0;       // who has the bosses in the rush that was asked for from here
bool s_IsRushOn = false;  // it has begun
double s_Since = 0.0;
const double BEGIN_SECONDS = 10.0;

/** A boss rush whose bosses `player` commands; the setting itself stays as it is. */
const char* StartMastersRush(int player) {
    if (IsTogether()) {
        SetNextMaster(player);  // (a seat of the room)
        const char* const refusal = StartRush();
        if (refusal != nullptr) {
            SetNextMaster(-1);
        }
        return refusal;
    }
    const char* const refusal = StartRush();
    if (refusal == nullptr) {
        s_Master = player;
        s_IsRushOn = false;
        s_Since = GetTime();
        coop::LendEnemies(player);
    }
    return refusal;
}

tools::Task s_GiveBack([] {
    if (s_Master == 0) {
        return;
    }
    s_IsRushOn = s_IsRushOn || features::IsModeOn();
    // (between the start that was asked for and the mode there may be a few frames)
    s_Since = !s_IsRushOn && runs::IsAsked("boss_rush") ? GetTime() : s_Since;
    if (s_IsRushOn ? !features::IsModeOn() : GetTime() - s_Since > BEGIN_SECONDS) {
        s_Master = 0;
        coop::LendEnemies(0);
    }
});

const char* StartMaster();

const Game GAMES[] = {
    {"Versus", "Mario's side against Luigi's, on the Versus page's set-up.", "ITEM_BADGE_SUPER_EMBLEM_L", StartVersus, true, true},
    {"Raid boss", "This week's raid boss, everyone against it together.", "ITEM_KEY_COMPLETE_ENEMY", StartRaid, true, true},
    {"Boss rush", "The story's bosses one after another, against the clock.", "ITEM_KEY_HAMMER_LV3", StartRush, true, true},
    {"Quiz party", "Trivia from the game's own data: A, B, X or Y answers, ten questions a round.", "ITEM_KEY_LUIGI__BOOK1", StartQuiz, true, true},
    {"Tattle-card duel", "Draft five cards each from the same twelve, then best of five rounds.", "ITEM_KEY_GHOST_DIARY", StartDuel, true, true},
    {"Bingo", "One card for everyone, played on your files: a square goes to whoever reaches it first.", "ITEM_KEY_COMPLETE_BADGE", StartBingo, true, true},
    {"Pit of 100 Trials together", "Everyone goes down the Pit of 100 Trials from its first floor: when one of you takes a floor's pipe, the others follow. "
                                   "It begins once the menu is closed.", "ITEM_KEY_POUCH", StartRoomPit, true, false},
    {"Dungeon master", "One of you commands the enemies: a boss rush where the bosses' moves are that player's picks.", "ITEM_KEY_CRYSTAL_STAR", StartMaster, true, true},
};
const char* s_Message = nullptr;

std::u16string Tr(const char* english) { return paper_cut::ToGameText(portTrGame(english)); }

/** The game that was chosen begins once nothing is open. */
void Leave() {
    game_ui::CloseAllLists();
    if (game_ui::IsStartMenuUp()) {
        game_ui::Notice(features::ToWide(portTr("It starts once the menu is closed.")));
    }
}

void Start(const Game& game) {
    const size_t depth = game_ui::GetListDepth();
    s_Message = game.start();
    if (s_Message != nullptr || game_ui::GetListDepth() > depth) {
        return;  // (the page of its own lies over this one)
    }
    Leave();
}

/** With several others the page asks which of them. */
const char* StartMaster() {
    static const char* s_Refusal;
    s_Refusal = nullptr;
    if (IsTogether() && GetRoomModeRefusal() != nullptr) {
        return GetRoomModeRefusal();
    }
    std::vector<int> players;
    for (int player = 1; player < coop::PLAYER_COUNT; player++) {
        if (IsTogether() ? GetRoom().getPlayer(player).isHere : coop::IsPlaying(player)) {
            players.push_back(player);
        }
    }
    if (players.empty()) {
        return "That seat has no controller.";
    }
    if (players.size() == 1) {
        return StartMastersRush(players[0]);
    }
    game_ui::ListPage page;
    page.title = [] { return Tr("Dungeon master"); };
    page.rows = [players] {
        std::vector<game_ui::ListRow> rows;
        for (const int player : players) {
            game_ui::ListRow row;
            char name[64];
            snprintf(name, sizeof(name), portTr("Player %d"), player + 1);
            row.name = IsTogether() ? GetShownName(player) : paper_cut::ToGameText(name);
            row.help = Tr(s_Refusal != nullptr ? s_Refusal : "This seat's player commands the bosses: on each of their turns, which move and on whom.");
            row.choose = [player] {
                s_Refusal = StartMastersRush(player);
                if (s_Refusal == nullptr) {
                    Leave();
                }
            };
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
    return nullptr;
}

}  // namespace

const char* StartPartyGame(int row) {
    return row >= 0 && row < static_cast<int>(sizeof(GAMES) / sizeof(GAMES[0])) ? GAMES[row].start() : "no such row";
}

void OpenPartyPage() {
    s_Message = nullptr;
    game_ui::ListPage page;
    page.title = [] { return Tr("Party..."); };
    page.rows = [] {
        std::vector<game_ui::ListRow> rows;
        for (const Game& game : GAMES) {
            game_ui::ListRow row;
            row.name = Tr(game.name);
            row.isDim = IsTogether() ? !game.isForRooms : !game.isAlone;
            row.help = Tr(s_Message != nullptr ? s_Message : row.isDim && game.isAlone ? "Leave the room first." : row.isDim ? runs::NOT_HERE : game.note);
            row.choose = [&game] { Start(game); };
            row.icon = [&game](::gfx::models::DefaultObj* icon) { return game_ui::PutItemOnIcon(icon, game.item); };
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
}

}  // namespace online
}  // namespace pce
