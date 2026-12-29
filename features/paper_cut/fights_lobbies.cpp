// The raid's lobbies and their board (extern/paper_cut/include/port/raid.h): a lobby is a room of online play, in the relay's list
// under this week's tag or only for friends who have its code. The host's game starts the raid when four are in, when he says so, or
// when the lobby's clock runs out; everybody in the room goes into it (online/room_mode.h). The steps and their words are Paper Cut's
// (its raid_aurora.c). A room here has no places for spectators.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "framework/kit.h"
#include "online/online.h"
#include "port/online_direct.h"
#include "port/hub.h"
#include "port/online_menu.h"
#include "port/raid.h"
#include "port/statesync.h"
#include "runs_start.h"
#include "tool_kit/tools.h"

extern "C" void portCoopNotice(const char* english);

namespace {

const double SEARCH_SECONDS = 20.0;  // for the list
const double GONE_SECONDS = 10.0;    // out of the room so long: it has ended
const int FULL = 4;

PortRaidLobby s_Lobby = {};
std::string s_Note;
double s_Since = 0.0;   // the host's clock, or the search
double s_GoneAt = 0.0;  // 0: in the room
bool s_IsStartAsked = false, s_WasHost = false;
bool s_IsForBoard = false;  // the search only fills the board

PortRaidBoardEntry s_Board[PORT_RAID_BOARD_MAX] = {};
int s_BoardCount = -1, s_BoardWeek = -1;  // -1: never asked

double GetTime() { return pce::online::GetTime(); }

/** What came of a step after the menu was closed is said over the game too. */
void Say(const char* note) {
    s_Note = note != nullptr ? note : "";
    if (!s_Note.empty()) {
        portCoopNotice(s_Note.c_str());
    }
}

double GetLimit() {
    const char* const seconds = getenv("TTYD_RAID_LOBBY_SECS");  // for a test
    return seconds != nullptr && atoi(seconds) > 0 ? atoi(seconds) : PORT_RAID_LOBBY_SECONDS;
}

void SetTag() {
    char tag[12];
    snprintf(tag, sizeof(tag), "-raid%d", portRaidWeek());
    portStateSyncListTag(tag);
}

void Clear() {
    portStateSyncListTag("");
    pce::online::ListNextRoom(nullptr);
    s_Lobby = PortRaidLobby();
    s_IsStartAsked = false;
    s_GoneAt = 0.0;
}

const char* GetHindrance() {
    if (portRaidV2On() == 0) {
        return "Raid lobbies are Showdown's.";
    }
    if (!pce::features::IsInGame()) {
        return "Start it in the field, with a file loaded.";
    }
    if (s_Lobby.state != PORT_RAID_LOBBY_OFF) {
        return "You're in a raid lobby already.";
    }
    if (portStateSyncOn() != 0) {
        return "You're in an online room: start the raid from Raid boss there, or leave the room first.";
    }
    return nullptr;
}

/** The relay has one line for each game: a hub is left first. */
void LeaveHub() {
    if (portHubState() != PORT_HUB_OFF) {
        portHubLeave();
    }
}

/** The host's name as the relay lists it: letters as they are, the others as %XX. Nothing that the game's texts take for a tag. */
std::string ReadName(const char* text) {
    std::string name;
    for (const char* c = text; *c != '\0' && name.size() < sizeof(PortRaidBoardEntry::name) - 1; c++) {
        unsigned char letter = static_cast<unsigned char>(*c);
        if (c[0] == '%' && c[1] != '\0' && c[2] != '\0') {
            const char hex[] = {c[1], c[2], '\0'};
            letter = static_cast<unsigned char>(strtol(hex, nullptr, 16));
            c += 2;
        }
        if (letter >= 0x20 && letter != 0x7f && strchr("<>{}\\%", letter) == nullptr) {
            name += static_cast<char>(letter);
        }
    }
    return name;
}

/** "rooms <N>", then a line "<CODE> <PLAYING>/<MAX> <NAME>" for each. */
void ReadBoard(const char* text) {
    s_BoardCount = 0;
    s_BoardWeek = portRaidWeek();
    for (const char* line = strchr(text, '\n'); line != nullptr && line[1] != '\0' && s_BoardCount < PORT_RAID_BOARD_MAX; line = strchr(line + 1, '\n')) {
        PortRaidBoardEntry entry = {};
        char name[96] = "";
        if (sscanf(line + 1, "%15s %d/%d %95s", entry.code, &entry.players, &entry.max, name) >= 3 && entry.players >= 0 && entry.max > 0 && entry.max <= 8) {
            snprintf(entry.name, sizeof(entry.name), "%s", ReadName(name).c_str());
            s_Board[s_BoardCount++] = entry;
        }
    }
}

int Search(bool isForBoard, const char** why) {
    s_Note.clear();
    if (s_Lobby.state == PORT_RAID_LOBBY_SEARCHING && s_IsForBoard && !isForBoard) {
        Clear();
    }
    if ((*why = GetHindrance()) != nullptr) {
        return 0;
    }
    SetTag();
    const std::string version = portStateSyncListVersionTagged();
    portStateSyncListTag("");
    s_Lobby.state = PORT_RAID_LOBBY_SEARCHING;
    s_IsForBoard = isForBoard;
    s_Since = GetTime();
    portRaidLobbyFetch(version.c_str());
    fprintf(stderr, "[raid] looking for lobbies (%s)\n", version.c_str());
    return 1;
}

void UpdateSearch() {
    static char s_Text[2048];
    int got = portRaidLobbyFetched(s_Text, sizeof(s_Text));
    if (got == 0 && GetTime() - s_Since > SEARCH_SECONDS) {
        got = -1;
    }
    if (got == 0) {
        return;
    }
    Clear();
    if (got > 0) {
        ReadBoard(s_Text);
        fprintf(stderr, "[raid] %d lobbies\n", s_BoardCount);
    }
    if (s_IsForBoard) {
        Say(got < 0 ? "The lobby list couldn't be reached." : nullptr);
        return;
    }
    const char* why = nullptr;
    for (int i = 0; got > 0 && i < s_BoardCount; i++) {
        if (s_Board[i].players < s_Board[i].max) {
            if (portRaidLobbyJoin(s_Board[i].code, 0, &why) == 0) {
                Say(why);
            }
            return;
        }
    }
    // Nobody's is open: this player's own, for the next one to find.
    Say(portRaidLobbyOpen(1, &why) != 0 ? "No lobby was open: yours is, for others to find." : why);
}

void UpdateLobby() {
    const pce::online::Room& room = pce::online::GetRoom();
    s_Lobby.players = std::max(portStateSyncPlayersNow(), 1);
    snprintf(s_Lobby.code, sizeof(s_Lobby.code), "%s", portStateSyncCode());
    if (portStateSyncOn() == 0 || portStateSyncPhase() == PORT_SYNC_FAILED) {
        s_GoneAt = s_GoneAt == 0.0 ? GetTime() : s_GoneAt;
        if (GetTime() - s_GoneAt > GONE_SECONDS) {
            const std::string note = portStateSyncNote();
            Clear();
            Say(note.empty() ? "The lobby closed." : note.c_str());
        }
        return;
    }
    s_GoneAt = 0.0;
    if (!room.isInRoom()) {
        return;  // on the way in
    }
    s_Lobby.host = room.isHost() ? 1 : 0;
    if (room.isHost() && !s_WasHost) {
        s_Since = GetTime();  // the room was passed on to this game: its clock starts anew
    }
    s_WasHost = room.isHost();
    s_Lobby.secondsLeft = -1;
    if (portRaidStatus()->active != 0) {
        s_Lobby.state = PORT_RAID_LOBBY_PLAYING;
        s_IsStartAsked = false;
        return;
    }
    if (s_Lobby.state == PORT_RAID_LOBBY_PLAYING) {
        s_Lobby.state = PORT_RAID_LOBBY_DONE;  // the host may start another, by nobody's clock
    }
    if (!room.isHost()) {
        return;
    }
    if (s_Lobby.state == PORT_RAID_LOBBY_OPEN) {
        const double left = GetLimit() - (GetTime() - s_Since);
        s_Lobby.secondsLeft = static_cast<int>(std::max(left, 0.0) + 0.99);
        s_IsStartAsked = s_IsStartAsked || left <= 0.0 || s_Lobby.players >= FULL;
    }
    const char* why = nullptr;
    if (s_IsStartAsked && !pce::runs::IsAsked("raid") && pce::features::IsFieldFree() && portRaidStart(&why) != 0) {
        s_IsStartAsked = false;  // (else once more in the next frame, until he is free)
        fprintf(stderr, "[raid] the lobby's raid starts with %d\n", s_Lobby.players);
    }
}

pce::tools::Task s_Task([] {
    // In a hub: its board, asked for once as the player comes in.
    static int s_Hub = PORT_HUB_OFF;
    const int hub = portHubState();
    if (hub == PORT_HUB_IN && s_Hub != PORT_HUB_IN && portRaidV2On() != 0 && s_Lobby.state == PORT_RAID_LOBBY_OFF) {
        const char* why = nullptr;
        portRaidBoardRefresh(&why);
    }
    s_Hub = hub;
    if (s_Lobby.state == PORT_RAID_LOBBY_OFF) {
        return;
    }
    if (!pce::tools::IsInGame()) {
        portRaidLobbyLeave();
    } else if (s_Lobby.state == PORT_RAID_LOBBY_SEARCHING) {
        UpdateSearch();
    } else {
        UpdateLobby();
    }
});

}  // namespace

extern "C" {

const PortRaidLobby* portRaidLobby(void) { return &s_Lobby; }
const char* portRaidLobbyNote(void) { return s_Note.c_str(); }

int portRaidLobbyOpen(int listed, const char** why) {
    s_Note.clear();
    if ((*why = GetHindrance()) != nullptr) {
        return 0;
    }
    LeaveHub();
    SetTag();
    const char* const name = portOnlineMenuName();
    pce::online::ListNextRoom(listed == 0 ? "" : name != nullptr && name[0] != '\0' ? name : "Raid");
    if (portStateSyncHost(0, 0) == 0) {
        *why = portStateSyncNote()[0] != '\0' ? portStateSyncNote() : "The lobby couldn't open.";
        Clear();
        return 0;
    }
    s_Lobby.state = PORT_RAID_LOBBY_OPEN;
    s_Lobby.host = s_Lobby.players = 1;
    s_Lobby.listed = listed != 0;
    s_Lobby.secondsLeft = static_cast<int>(GetLimit());
    s_Since = GetTime();
    s_WasHost = true;
    fprintf(stderr, "[raid] lobby opened, %s\n", listed != 0 ? "listed" : "for friends");
    return 1;
}

int portRaidLobbyJoin(const char* code, int watch, const char** why) {
    s_Note.clear();
    if ((*why = GetHindrance()) != nullptr) {
        return 0;
    }
    if (code == nullptr || code[0] == '\0') {
        *why = "That lobby is gone: refresh the board.";
        return 0;
    }
    if (watch != 0) {
        *why = pce::runs::NOT_HERE;
        return 0;
    }
    LeaveHub();
    SetTag();  // (should the room pass to this game, it stays in the same list)
    portDirectFoundListed(code);
    if (portStateSyncJoin(code) == 0) {
        *why = portStateSyncNote()[0] != '\0' ? portStateSyncNote() : "That lobby couldn't be joined.";
        Clear();
        return 0;
    }
    s_Lobby.state = PORT_RAID_LOBBY_OPEN;
    s_Lobby.listed = s_Lobby.players = 1;
    s_Lobby.secondsLeft = -1;
    s_WasHost = false;
    return 1;
}

int portRaidLobbyQuick(int watch, const char** why) {
    if (watch != 0) {
        *why = pce::runs::NOT_HERE;
        return 0;
    }
    return Search(false, why);
}

void portRaidLobbyStartNow(void) {
    if ((s_Lobby.state == PORT_RAID_LOBBY_OPEN || s_Lobby.state == PORT_RAID_LOBBY_DONE) && s_Lobby.host != 0) {
        s_IsStartAsked = true;
    }
}

void portRaidLobbyLeave(void) {
    if (s_Lobby.state == PORT_RAID_LOBBY_OFF) {
        return;
    }
    if (s_Lobby.state != PORT_RAID_LOBBY_SEARCHING) {
        portStateSyncLeave();
    }
    Clear();
}

int portRaidBoardRefresh(const char** why) { return Search(true, why); }
int portRaidBoardCount(void) { return s_BoardWeek == portRaidWeek() ? s_BoardCount : -1; }
const PortRaidBoardEntry* portRaidBoardAt(int i) { return i >= 0 && i < s_BoardCount ? &s_Board[i] : nullptr; }

}  // extern "C"
