// The bingo card in the game's own menus. The card itself, its goals, its marks and the lockout room are Paper Cut's
// (extern/paper_cut/src/aurora/bingo_card_aurora.c), so a code gives the same card in both games; the small card over the
// picture is too, and what a goal asks of the file is in features/paper_cut/fights_story.cpp.
#include "bingo.h"
#include "../online/online.h"

#include <string.h>

#include "../framework/mode.h"
#include "../mode_kit/kit.h"
#include "port/party.h"
#include "port/statesync.h"
#include "port/together.h"
#include "port/online_menu.h"

bool pce_IsGuestFile();  // features/online/world.cpp

namespace pce {
namespace {

using namespace modes;

// The seed of the card that this player has as a guest of another one's adventure; "": none.
const char GUEST_CARD[] = "bingo.guest";

const int SIZE = 5;
const int CELLS = PORT_BINGO_CELLS;
const int LINES = 2 * SIZE + 2;  // the rows, the columns, and the two diagonals

int GetCell(int line, int place) {
    if (line < SIZE) {
        return line * SIZE + place;
    }
    if (line < 2 * SIZE) {
        return place * SIZE + line - SIZE;
    }
    return line == 2 * SIZE ? place * SIZE + place : place * SIZE + SIZE - 1 - place;
}

std::string GetGoalText(int cell) {
    char text[160];
    portBingoCellText(cell, 1, text, sizeof(text));
    return text;
}

bool HasCard() { return portBingoSeed()[0] != '\0'; }

int GetSeconds() { return static_cast<int>(portBingoElapsed() / 1000); }

/** What the notices have told of. */
struct Told {
    std::string code;
    u32 done = 0;
    u32 taken = 0;  // by others, in a lockout room
    int lines = 0;
};
Told s_Told;

Told GetNow() {
    Told now;
    now.code = portBingoSeed();
    for (int i = 0; i < CELLS; i++) {
        now.done |= portBingoDone(i) ? 1u << i : 0;
        now.taken |= portBingoOwner(i) == 2 ? 1u << i : 0;
    }
    now.lines = portBingoLines();
    return now;
}

/** Tells of squares as they are reached. */
void Watch(bool) {
    static int s_Changes = -1;
    if (!IsInGame() || features::IsModeOn() || (portBingoChanges() == s_Changes && s_Told.code == portBingoSeed())) {
        return;
    }
    s_Changes = portBingoChanges();
    const Told now = GetNow(), before = s_Told;
    s_Told = now;
    if (now.code.empty() || now.code != before.code) {
        return;  // (another card: what it has is nothing new)
    }
    std::string notice;
    for (int i = 0; i < CELLS; i++) {
        if ((now.done & ~before.done) >> i & 1) {
            notice = FormatLabel("BINGO_MARKED", {GetGoalText(i)});
        } else if ((now.taken & ~before.taken) >> i & 1) {
            notice = FormatLabel("BINGO_TAKEN", {GetGoalText(i)});
        }
    }
    if (now.lines > before.lines) {
        if (before.lines == 0) {
            SaveNumber("bingo.line", GetSeconds());
            ReportGoal("bingo", "played");
        }
        notice = FormatLabel("BINGO_LINE", {std::to_string(now.lines), GetClock(GetSeconds())});
    }
    if (now.lines == LINES && before.lines != LINES) {
        SaveNumber("bingo.all", GetSeconds());
        notice = FormatLabel("BINGO_FULL", {GetClock(GetSeconds())});
    }
    if (!notice.empty()) {
        ShowNotice(notice);
    }
}
FrameFunction s_Watch(Watch);

// ---------------------------------------------------------------------------------------------------------------------

void Open();
void OpenCard(int cursor);

/** A new card; with no code a random one. */
void Begin(const std::string& code) {
    online::SetMemory(GUEST_CARD, "");
    portBingoNew(code.c_str());
    // What the file has already is marked at once, without a word.
    bingo::Check();
    s_Told = GetNow();
    Save("bingo.code", portBingoSeed());
    Save("bingo.line", "");
    Save("bingo.all", "");
    Say(FormatLabel("BINGO_BEGUN", {portBingoSeed(), std::to_string(portBingoCount())}), [] { OpenCard(0); });
}

std::string GetLineName(int line) {
    if (line < SIZE) {
        return FormatLabel("BINGO_ROW", {std::to_string(line + 1)});
    }
    if (line < 2 * SIZE) {
        return FormatLabel("BINGO_COLUMN", {std::to_string(line - SIZE + 1)});
    }
    return GetText(line == 2 * SIZE ? "BINGO_DOWN" : "BINGO_UP");
}

/** The square counts for the player: in a lockout room only one that is theirs. */
bool IsOwn(int cell) { return portBingoDone(cell) && (!portBingoLockout() || portBingoOwner(cell) == 1); }

void OpenCard(int cursor) {
    std::vector<std::string> rows;
    for (int line = 0; line < LINES; line++) {
        int count = 0;
        for (int i = 0; i < SIZE; i++) {
            count += IsOwn(GetCell(line, i)) ? 1 : 0;
        }
        rows.push_back(FormatLabel("BINGO_LINE_ROW", {GetLineName(line), std::to_string(count)}));
    }
    // The card itself, a letter for each goal.
    std::string picture;
    for (int i = 0; i < CELLS; i++) {
        picture += IsOwn(i) ? "X" : portBingoOwner(i) == 2 ? "o" : "-";
        picture += i % SIZE == SIZE - 1 ? "   " : "";
    }
    Ask(FormatLabel("BINGO_CARD", {portBingoSeed(), std::to_string(portBingoLines()), picture}), rows,
        [](int line) {
            if (line < 0) {
                Open();
                return;
            }
            std::string text;
            for (int i = 0; i < SIZE; i++) {
                const int cell = GetCell(line, i);
                text += FormatLabel(IsOwn(cell) ? "BINGO_DONE" : portBingoOwner(cell) == 2 ? "BINGO_OTHERS" : "BINGO_OPEN", {GetGoalText(cell)});
                text += i + 1 < SIZE ? "\n" : "";
            }
            Say(text, [line] { OpenCard(line); });
        },
        "MODE_KIT_BACK", cursor);
}

/** Everyone who types the same room gets its first player's card. */
void JoinRoom() {
    const std::string room = AskText(GetText("BINGO_ROOM_KEYBOARD"), 8);
    if (!room.empty()) {
        online::SetMemory(GUEST_CARD, "");  // (each player's own from here on)
        portBingoJoinOnline(room.c_str(), portOnlineMenuName(), portBingoSeed());
    }
    if (portBingoRoom()[0] == '\0') {
        Say(GetText(room.empty() ? "BINGO_ROOM_NONE" : "BINGO_ROOM_SHORT"), Open);
        return;
    }
    Say(FormatLabel("BINGO_ROOM_JOINED", {portBingoRoom()}), Open);
}

void Open() {
    enum Row { ROW_NEW, ROW_TYPE, ROW_ROOM, ROW_LEAVE, ROW_SHOW, ROW_STOP };
    std::string text = GetText("BINGO_NONE");
    std::vector<std::string> rows;
    std::vector<int> kinds;
    const auto add = [&](Row kind, const char* label) {
        rows.push_back(GetText(label));
        kinds.push_back(kind);
    };
    const bool isInRoom = portBingoRoom()[0] != '\0';
    if (HasCard()) {
        text = FormatLabel("BINGO_STATUS", {portBingoSeed(), std::to_string(portBingoCount()), GetClock(GetSeconds())});
        if (isInRoom) {
            text += "\n" + FormatLabel("BINGO_ROOM", {portBingoRoom()});
        } else if (const int line = static_cast<int>(portBingoFirstLine() / 1000)) {
            text += "\n" + FormatLabel("BINGO_FIRST_LINE", {GetClock(line)});
        }
        add(ROW_SHOW, "BINGO_SHOW");
    }
    if (!isInRoom) {  // (the room's card is everybody's)
        add(ROW_NEW, "BINGO_NEW");
        add(ROW_TYPE, "BINGO_TYPE");
        add(ROW_ROOM, "BINGO_JOIN");
        if (HasCard()) {
            add(ROW_STOP, "BINGO_STOP");
        }
    } else {
        add(ROW_LEAVE, "BINGO_LEAVE");
    }
    Ask(text, rows, [kinds](int row) {
        switch (row < 0 ? -1 : kinds[static_cast<size_t>(row)]) {
        case ROW_NEW:
            Begin("");
            break;
        case ROW_TYPE: {
            const std::string code = AskText(GetText("BINGO_KEYBOARD"), PORT_BINGO_SEED_MAX);
            code.empty() ? Open() : Begin(code);
            break;
        }
        case ROW_ROOM:
            JoinRoom();
            break;
        case ROW_LEAVE:
            portBingoLeaveRoom();
            Open();
            break;
        case ROW_SHOW:
            OpenCard(0);
            break;
        case ROW_STOP:
            portBingoClear();
            Save("bingo.code", "");
            Open();
            break;
        default:
            break;
        }
    });
}

/** The card of the day has the date as its code. */
void OpenToday() {
    if (portBingoSeed() == GetDate()) {
        OpenCard(0);
    } else if (!HasCard()) {
        Begin(GetDate());
    } else if (portBingoRoom()[0] != '\0') {
        Open();
    } else {
        Ask(GetText("BINGO_REPLACE"), {GetText("MODE_KIT_YES")}, [](int row) { row == 0 ? Begin(GetDate()) : Open(); }, "MODE_KIT_NO");
    }
}

void Start() {
    const bool isToday = GetScriptValue("mode.today") == "bingo";
    SetScriptValue("mode.today", "");
    isToday ? OpenToday() : Open();
}
Mode s_Mode("bingo", Start);

}  // namespace

bool bingo::IsCardOfFile() {
    return (online::GetMemory(GUEST_CARD) == portBingoSeed()) == pce_IsGuestFile();
}

void bingo::StartTogether(const char* seed, bool isTeam) {
    std::string room;
    for (const char* code = portStateSyncCode(); *code != '\0'; code++) {
        if (*code != '-') {
            room += *code;
        }
    }
    if (room.empty() || isTeam) {
        // (in one adventure there is one card, which everybody fills, and nobody is first)
        portBingoLeaveRoom();
        online::SetMemory(GUEST_CARD, isTeam && online::GetRoom().isInRoom() && !online::GetRoom().isHost() ? seed : "");
        if (!isTeam || strcmp(portBingoSeed(), seed) != 0) {
            portBingoNew(seed);
        }
        if (isTeam) {
            portBingoSetTeam();
        }
        return;
    }
    online::SetMemory(GUEST_CARD, "");
    portBingoJoinOnline(room.c_str(), portOnlineMenuName(), seed);
}

}  // namespace pce
