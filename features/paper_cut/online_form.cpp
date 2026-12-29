// The online pages in the pause menu's Settings tab, in the game's windows and with its buttons, as Paper Cut has them on its Start menu
// (docs/ONLINE_PAGES.md): short pages one behind the other instead of one long one. The mouse has online_page.cpp for the same things.
#include <stdio.h>

#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "online/online.h"
#include "online_calls.h"
#include "online_rules.h"
#include "online_seats.h"
#include "online_rows.h"
#include "port/friends.h"
#include "port/labs.h"
#include "port/lan_find.h"
#include "port/online.h"
#include "port/online_direct.h"
#include "port/online_fail.h"
#include "port/online_menu.h"
#include "port/online_social.h"
#include "port/online_status.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "code_cards.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"

extern "C" void portTitleOpenMultiplayer(void);  // features/title_menu
extern "C" int portOnlinePeekInvite(char* out, size_t size);  // settings/features/invite.cpp
extern "C" int portOnlineTakeInvite(char* out, size_t size);

namespace {

namespace online = pce::online;

enum Page { PAGE_HOME, PAGE_PLAYERS, PAGE_PLAYER, PAGE_SEATS, PAGE_ROOMS, PAGE_FRIENDS, PAGE_OPTIONS, PAGE_RULES, PAGE_RELAY };
Page s_Page = PAGE_HOME;
int s_Seat = -1;  // of PAGE_PLAYER

enum Id {
    ID_BACK = 1,
    ID_HOST,
    ID_JOIN,
    ID_PASTE,
    ID_INVITE,
    ID_RESUME,
    ID_RETRY,
    ID_CLOSE,
    ID_CODE,
    ID_LINK,
    ID_QR,
    ID_NEW,
    ID_COME,
    ID_EVERYONE,
    ID_LEAVE,
    ID_END,
    ID_NAME,
    ID_LIST_MINE,
    ID_STREAMER,
    ID_CLEAR,
    ID_DOOR,
    ID_REFRESH,
    ID_CALL,
    ID_GO,
    ID_MUTE,
    ID_FRIEND,
    ID_SWAP,
    ID_WATCH,
    ID_PASS,
    ID_REMOVE,
    ID_CLOSE_TO,
    ID_NOTHING,
    ID_JOIN_ADDRESS,
    ID_HOST_ADDRESS,
    ID_PORT,
    ID_PAGES = 100,    // and the page
    ID_SEATS = 200,    // and the character
    ID_PERSONS = 300,  // and the place in the room
    ID_LAN = 400,
    ID_LISTED = 500,
    ID_PALS = 600,
    ID_BEFORE = 700,
};

bool IsIn() { return portStateSyncOn() != 0 && portStateSyncPhase() != PORT_SYNC_FAILED; }

struct Rows {
    PortPauseRow* out;
    int max, count = 0;

    PortPauseRow& add(const PortPauseRow& row) {
        static PortPauseRow s_Lost;
        return count < max ? out[count++] = row : s_Lost = row;
    }
    PortPauseRow& add(const char* label, const char* note, int id, unsigned flags = 0) { return add(portPauseRow(label, note, nullptr, id, flags)); }
    void toggle(const char* label, const char* note, int id, bool isOn) { add(portPauseRow(label, note, isOn ? "On" : "Off", id)); }
    /** A name, which is no text of ours. */
    PortPauseRow& name(const std::string& text, const char* note, int id, unsigned flags = 0) {
        PortPauseRow row = portPauseRow(nullptr, note, nullptr, id, flags);
        snprintf(row.text, sizeof(row.text), "%s", text.c_str());
        return add(row);
    }
    void page(const char* label, const char* note, Page page) { add(label, note, ID_PAGES + page); }
};

void SetValue(PortPauseRow& row, const std::string& value) { snprintf(row.value, sizeof(row.value), "%s", value.c_str()); }
std::string GetName(int seat) { return pce::shared::ToUtf8(online::GetShownName(seat)); }

void AddHomeOutside(Rows& rows) {
    char code[16], name[64];
    int isHosted = 0;
    if (portStateSyncPhase() == PORT_SYNC_FAILED) {
        static char s_Title[200], s_Hint[400];
        portOnlineFailText(portOnlineFailNow(), portStateSyncNote(), 0, s_Title, sizeof(s_Title), s_Hint, sizeof(s_Hint));
        PortPauseRow row = portPauseRow(nullptr, s_Hint, nullptr, ID_NOTHING, PORT_PAUSE_ROW_NOTE_MADE | PORT_PAUSE_ROW_WRAP);
        snprintf(row.text, sizeof(row.text), "%s", s_Title);
        rows.add(row);
        if (portOnlineFailRetry(portOnlineFailNow())) {
            rows.add("Try again", nullptr, ID_RETRY);
        }
        rows.add("Back", nullptr, ID_CLOSE);
        return;
    }
    if (portOnlinePeekInvite(code, sizeof(code)) != 0) {
        rows.add("Join the invite's room", nullptr, ID_INVITE);
    }
    if (portStateSyncResumeOffer(name, sizeof(name), &isHosted)) {
        rows.add(isHosted ? "Open your room again" : "Rejoin the room",
                 isHosted ? "The game closed while you hosted: the same code, and your friends come back to their seats."
                          : "The game closed while you were in this room: back in it, in your seat.",
                 ID_RESUME);
    }
    rows.add("Host a room", "Opens a room with a code to give your friends: up to four play.", ID_HOST);
    rows.add("Join by code", "Type your friend's code.", ID_JOIN);
    rows.add("Paste the code", "A room's code or link from the clipboard.", ID_PASTE);
    rows.page("Open rooms...", "Rooms anyone can join, and those on this network.", PAGE_ROOMS);
    rows.add("Join by address...", "Type the host's address (and :port when it isn't 47700).", ID_JOIN_ADDRESS);
    rows.add("Host by address", "Waits on your port: on the same network, or with the port forwarded or a VPN.", ID_HOST_ADDRESS);
    SetValue(rows.add("Port", "Hosting by address: the port others connect to.", ID_PORT), std::to_string(portOnlineMenuPort()));
    rows.page("Friends...", "Your friends, and those you have played with.", PAGE_FRIENDS);
    rows.page("Online options...", "Your name, the room list and what others see.", PAGE_OPTIONS);
}

void AddHomeInside(Rows& rows) {
    online::Room& room = online::GetRoom();
    char line[96];
    if (portOnlineJoinLine(line, sizeof(line))) {
        rows.name(line, portOnlineJoinAdvice(), ID_NOTHING);
    }
    if (room.getPhase() == online::Room::PHASE_RECONNECTING) {
        rows.add("Reconnecting...", "The same room comes back by itself: your friends keep their seats.", ID_NOTHING);
        if (room.isHost()) {
            rows.add("Start a new room", "This one is given up: your friends need the new code.", ID_NEW, PORT_PAUSE_ROW_CONFIRM);
        }
    }
    if (!room.getCode().empty()) {
        SetValue(rows.add("Room code", "Copies it: send it to your friends (Online, Join by code).", ID_CODE),
                 pce::shared::ToUtf8(online::GetShownCode(room.getCode())));
        rows.add("Copy invite link", "Send the link: a click on it opens the game on this room.", ID_LINK);
        if (!portStreamerMode()) {
            rows.add("Show QR code", "Your friend scans it with their phone, and Paper Cut opens on this room.", ID_QR);
        }
    }
    char address[100];
    if (portStateSyncPort() != 0 && portOnlineLocalAddress(address, sizeof(address))) {
        char shown[120];
        snprintf(shown, sizeof(shown), "%s:%d", address, portStateSyncPort());
        portStreamerCode(shown, shown, sizeof(shown));
        SetValue(rows.add("Your address", nullptr, ID_NOTHING), shown);
    }
    if (room.isInRoom()) {
        rows.page("Players...", "Who is here: call them, mute them, make friends.", PAGE_PLAYERS);
        if (online::CanComeAlong()) {
            rows.add("Play along", "The host shares his adventure: yours waits for you meanwhile.", ID_COME);
        }
        if (!room.isHost() && online::IsWorldShared()) {
            rows.page("Who's who...", "Who you play in the host's game.", PAGE_SEATS);
        }
        const char* why = nullptr;
        if (online::CanCall(online::CALL_EVERYONE, -1, &why)) {
            rows.add("Call everyone", "Everyone is asked to come to you.", ID_EVERYONE);
        }
        if (!room.isHost() && portStateSyncRuleDiffs() > 0) {
            rows.page("Rules...", "The host's rule settings that differ from yours: the room plays on the host's.", PAGE_RULES);
        }
    }
    rows.page("Online options...", "Your name, the room list and what others see.", PAGE_OPTIONS);
    rows.add("Leave the room", room.isHost() && online::IsTogether() ? "The next player hosts from here and everyone else plays on; you leave the room." : nullptr, ID_LEAVE,
             PORT_PAUSE_ROW_CONFIRM);
    if (room.isHost() && online::IsTogether()) {
        rows.add("End the room for everyone", "Each of you goes on alone from here, with everything you have now.", ID_END, PORT_PAUSE_ROW_CONFIRM);
    }
}

void AddPlayers(Rows& rows) {
    for (int seat = 0; seat < online::MAX_PLAYERS; seat++) {
        const online::Player& player = online::GetRoom().getPlayer(seat);
        if (!player.isHere) {
            continue;
        }
        const bool isOwn = seat == online::GetRoom().getSeat();
        PortPauseRow& row = rows.name(std::to_string(seat + 1) + "P " + GetName(seat), isOwn ? "Your seat." : nullptr, isOwn ? ID_NOTHING : ID_PERSONS + seat);
        const char* const title = portStateSyncPlayerTitleShown(seat + 1);
        SetValue(row, !player.isConnected && !isOwn ? portTr("Reconnecting...") : seat == 0 ? portTr("The host") : online::GetCharacter(seat) == online::WATCHER ? portTr("Watching") : title[0] != '\0' ? portTr(title) : "");
    }
}

void AddPlayer(Rows& rows) {
    online::Room& room = online::GetRoom();
    if (s_Seat < 0 || !room.getPlayer(s_Seat).isHere) {
        s_Page = PAGE_PLAYERS;
        AddPlayers(rows);
        return;
    }
    const int player = s_Seat + 1;
    const char* why = nullptr;
    rows.name(GetName(s_Seat), nullptr, ID_NOTHING, PORT_PAUSE_ROW_HEADING);
    if (online::CanCall(online::CALL_COME, s_Seat, &why)) {
        rows.add("Come to me", nullptr, ID_CALL);
    }
    if (online::CanCall(online::CALL_GO, s_Seat, &why)) {
        rows.add("Go to them", nullptr, ID_GO);
    }
    if (const int state = portFriendsAddState(player); state == PORT_ADD_THEY || state == PORT_ADD_CAN) {
        rows.add(state == PORT_ADD_THEY ? "They asked: add as friend" : "Add as friend", "It's done once they say yes too.", ID_FRIEND);
    }
    if (online::GetWatchedSeat() == s_Seat || online::CanWatchBattle(s_Seat)) {
        rows.add(online::GetWatchedSeat() == s_Seat ? "Stop watching" : "Watch", nullptr, ID_WATCH);
    }
    rows.toggle("Mute", nullptr, ID_MUTE, portFriendsMuted(player) != 0);
    if (room.isHost()) {
        if (online::GetCharacter(s_Seat) != 0 && online::GetCharacter(s_Seat) != online::WATCHER) {
            rows.add("Swap seats", "You play who they play, and they play yours.", ID_SWAP);
        }
        if (portLabOn("handoff")) {
            rows.add("Pass the room", "They host from here.", ID_PASS, PORT_PAUSE_ROW_CONFIRM);
        }
        rows.add("Remove", "They go back to their own adventure, and can't come back in this time.", ID_REMOVE, PORT_PAUSE_ROW_CONFIRM);
        rows.add("Remove and close", "Removed, and the room is closed to new players: only those who were in it can come back.", ID_CLOSE_TO,
                 PORT_PAUSE_ROW_CONFIRM);
    }
}

void AddSeats(Rows& rows) {
    static const char* const s_Names[] = {"A Mario of my own", "The host's Mario (the host is asked)", "The partner, or Luigi", "Player 3's companion",
                                          "Player 4's companion", "Nobody: only watch"};
    static_assert(online::WATCHER == 5, "the names are in the order of the characters");
    for (int character = 0; character <= online::WATCHER; character++) {
        const bool isMine = online::GetCharacter(online::GetRoom().getSeat()) == character;
        rows.add(portPauseRow(s_Names[character], "In the host's game you see it with the host's camera, and what you do is done there.",
                              isMine ? "On" : nullptr, ID_SEATS + character));
    }
}

void AddRooms(Rows& rows) {
    if (portLabOn("lan_find")) {
        rows.add("On this network", nullptr, ID_NOTHING, PORT_PAUSE_ROW_HEADING);
        portLanFindListen();
        PortLanRoom room;
        if (portLanFindCount() == 0) {
            rows.add("No rooms on this network", nullptr, ID_NOTHING, PORT_PAUSE_ROW_DIM);
        }
        for (int i = 0; i < 8 && portLanFindGet(i, &room); i++) {
            const bool isGood = room.ok;
            PortPauseRow& row = rows.name(portStreamerMode() || room.name[0] == '\0' ? portTr("A player") : room.name,
                                          isGood ? "Join" : "Another version of Paper Cut or of the game: it can't be joined from here.", isGood ? ID_LAN + i : ID_NOTHING,
                                          isGood ? 0 : PORT_PAUSE_ROW_DIM);
            SetValue(row, std::to_string(room.players) + "/" + std::to_string(room.max));
        }
    }
    rows.add("Open rooms", nullptr, ID_NOTHING, PORT_PAUSE_ROW_HEADING);
    const int state = portOnlineMenuListState();
    rows.add(state == PORT_ROOM_LIST_NONE ? "Look for open rooms" : "Refresh", nullptr, ID_REFRESH);
    if (state == PORT_ROOM_LIST_LOADING) {
        rows.add("Looking for rooms...", nullptr, ID_NOTHING, PORT_PAUSE_ROW_DIM);
    } else if (state == PORT_ROOM_LIST_FAILED || state == PORT_ROOM_LIST_OLD_RELAY) {
        rows.add("The relay isn't answering right now: try again later.", nullptr, ID_NOTHING, PORT_PAUSE_ROW_DIM);
    } else if (state == PORT_ROOM_LIST_READY) {
        char code[16], name[64];
        int players = 0;
        if (portOnlineMenuListCount() == 0) {
            rows.add("No open rooms right now", "Host one with List my room on.", ID_NOTHING, PORT_PAUSE_ROW_DIM);
        }
        for (int i = 0; i < 24 && portOnlineMenuListGet(i, code, sizeof(code), name, sizeof(name), &players); i++) {
            SetValue(rows.name(portStreamerMode() ? portTr("A player") : name, "Join", ID_LISTED + i),
                     std::to_string(players) + "/" + std::to_string(portOnlineMenuListMax(i)));
        }
    }
}

void AddFriends(Rows& rows) {
    PortPal pal;
    if (portPalCount() == 0 && portFriendsCount() == 0) {
        rows.add("No friends yet", "In a room: Players, choose them, then Add as friend.", ID_NOTHING, PORT_PAUSE_ROW_DIM);
    }
    for (int i = 0; i < 16 && portPalAt(i, &pal); i++) {
        rows.name(portStreamerMode() ? portTr("A friend") : pal.name, pal.friendly ? "Play together" : "Not finished", pal.friendly ? ID_PALS + i : ID_NOTHING);
    }
    if (portFriendsCount() > 0) {
        rows.add("Played before", nullptr, ID_NOTHING, PORT_PAUSE_ROW_HEADING);
    }
    char name[64], code[16];
    int isHosted = 0;
    for (int i = 0; i < 16 && portFriendsGet(i, name, sizeof(name), code, sizeof(code), &isHosted); i++) {
        rows.name(portStreamerMode() ? portTr("A player") : name, isHosted ? "Open your room again" : "Join their room", ID_BEFORE + i);
    }
}

void AddOptions(Rows& rows) {
    if (!IsIn()) {
        SetValue(rows.add("Your name", "What the others see in the room: at first a made-up name. Up to 24 letters.", ID_NAME), portOnlineMenuName());
        rows.toggle("List my room", "Rooms you host are in the room list: anyone can join them. Off, only those with the code can.", ID_LIST_MINE, portOnlineMenuListMine() != 0);
    } else if (online::GetRoom().isHost()) {
        rows.toggle("Keep new players out", "Only those who have been in this room can come in. Those who are here stay.", ID_DOOR, portFriendsDoorShut() != 0);
    }
    rows.toggle("Streamer mode", "Room codes, addresses and other players' names are never on screen: invite with Copy invite link.", ID_STREAMER, portStreamerMode() != 0);
    rows.toggle("See-through players", "The other players are drawn see-through, so they never hide you or the way ahead.", ID_CLEAR, online::ArePlayersClear());
}

void AddRules(Rows& rows) {
    for (const online::RuleDifference& one : online::GetRuleDifferences()) {
        if (rows.count >= rows.max - 1) {
            break;
        }
        SetValue(rows.name(online::GetRuleName(one.key), nullptr, ID_NOTHING, PORT_PAUSE_ROW_WRAP), online::GetRuleValue(one.key, one.host));
    }
}

/** Who played which part of the file (Relay playthrough). */
void AddRelay(Rows& rows) {
    for (const std::u16string& line : online::GetRelayLines()) {
        if (rows.count < rows.max) {
            rows.name(pce::shared::ToUtf8(line), nullptr, ID_NOTHING, PORT_PAUSE_ROW_WRAP);
        }
    }
}

int GetRows(PortPauseRow* out, int max) {
    Rows rows = {out, max};
    if (!portOnlineMenuHasRelay()) {
        rows.add("This build has no online service.", nullptr, ID_NOTHING, PORT_PAUSE_ROW_DIM);
        return rows.count;
    }
    const bool isOfRoom = s_Page == PAGE_PLAYERS || s_Page == PAGE_PLAYER || s_Page == PAGE_SEATS || s_Page == PAGE_RULES;
    if ((isOfRoom && !online::GetRoom().isInRoom()) || ((s_Page == PAGE_ROOMS || s_Page == PAGE_FRIENDS) && IsIn())) {
        s_Page = PAGE_HOME;  // the room is over, or has begun
    }
    if (s_Page != PAGE_HOME) {
        rows.add("Back", nullptr, ID_BACK);
    }
    switch (s_Page) {
        case PAGE_HOME:
            IsIn() ? AddHomeInside(rows) : AddHomeOutside(rows);
            if (static const pce::paper_cut::Row s_IsRelay("relay_play", 0); s_IsRelay != 0 && pce::features::IsInGame()) {
                rows.page("Relay playthrough...", "Who played which part of this file.", PAGE_RELAY);
            }
            break;
        case PAGE_PLAYERS:
            AddPlayers(rows);
            break;
        case PAGE_PLAYER:
            AddPlayer(rows);
            break;
        case PAGE_SEATS:
            AddSeats(rows);
            break;
        case PAGE_ROOMS:
            AddRooms(rows);
            break;
        case PAGE_FRIENDS:
            AddFriends(rows);
            break;
        case PAGE_OPTIONS:
            AddOptions(rows);
            break;
        case PAGE_RULES:
            AddRules(rows);
            break;
        case PAGE_RELAY:
            AddRelay(rows);
            break;
    }
    return rows.count;
}

void OnCode(const char* text) {
    if (text != nullptr && text[0] != '\0') {
        portStateSyncJoin(text);
    }
}
void OnAddress(const char* text) {
    if (text != nullptr && text[0] != '\0') {
        // (a name without a dot is a computer of this network; without the port it would be taken for a code)
        const std::string address = text;
        portStateSyncJoin(address.find_first_of(".:") == std::string::npos ? (address + ":" + std::to_string(PORT_ONLINE_DEFAULT_PORT)).c_str() : text);
    }
}
void OnPort(const char* text) {
    if (const int port = text != nullptr ? atoi(text) : 0) {
        portOnlineMenuSetPort(port);
    }
}
void OnName(const char* text) { portOnlineMenuSetName(text); }

/** From a list: whoever is in it is no friend yet, so the way to him isn't direct. */
const char* JoinListed(const char* code) {
    if (strpbrk(code, ".:") == nullptr) {
        portDirectFoundListed(code);
    }
    portStateSyncJoin(code);
    s_Page = PAGE_HOME;
    return nullptr;
}

const char* ChoosePlayer(int id) {
    const int seat = s_Seat, player = s_Seat + 1;
    const char* why = nullptr;
    switch (id) {
        case ID_CALL:
        case ID_GO:
            return online::SendCall(id == ID_CALL ? online::CALL_COME : online::CALL_GO, seat, &why) ? "Asked." : why;
        case ID_FRIEND:
            // (a friend of the same name: whether it is the same person is asked on the full page)
            return portFriendsAdd(player, 0, &why) ? "Asked: it's done once they say yes too." : why;
        case ID_WATCH:
            online::WatchBattle(online::GetWatchedSeat() == seat ? -1 : seat);
            return nullptr;
        case ID_SWAP:
            return online::TradeWith(seat) ? nullptr : "Not now: once everyone can walk again.";
        case ID_PASS:
            online::GetRoom().passTo(seat);
            s_Page = PAGE_HOME;
            return nullptr;
        case ID_REMOVE:
            portStateSyncRemove(player);
            s_Page = PAGE_PLAYERS;
            return nullptr;
        case ID_CLOSE_TO:
            portFriendsRemoveClose(player);
            s_Page = PAGE_PLAYERS;
            return nullptr;
        default:
            return nullptr;
    }
}

const char* Choose(int id, int dir) {
    // The switches, which left and right change as well.
    switch (id) {
        case ID_LIST_MINE:
            portOnlineMenuSetListMine(portOnlineMenuListMine() == 0);
            return nullptr;
        case ID_STREAMER:
            portStreamerSetMode(portStreamerMode() == 0);
            return nullptr;
        case ID_CLEAR:
            online::SetPlayersClear(!online::ArePlayersClear());
            return nullptr;
        case ID_DOOR:
            portFriendsDoorSet(portFriendsDoorShut() == 0);
            return nullptr;
        case ID_MUTE:
            portFriendsMutePlayer(s_Seat + 1, portFriendsMuted(s_Seat + 1) == 0);
            return nullptr;
        default:
            break;
    }
    if (dir != 0) {
        return nullptr;
    }
    char text[128];
    const char* why = nullptr;
    std::string pasted;
    switch (id) {
        case ID_BACK:
            s_Page = s_Page == PAGE_PLAYER ? PAGE_PLAYERS : PAGE_HOME;
            return nullptr;
        case ID_HOST:
            if (!pce::features::IsInGame()) {
                return "Load a file first: the others play your adventure with you.";
            }
            portStateSyncHost(0, 0);
            return nullptr;
        case ID_JOIN:
            portPauseTextOpen("Join by code", "", PORT_ONLINE_CODE_LENGTH, PORT_ONLINE_CODE_CHARS, OnCode);
            return nullptr;
        case ID_PASTE:
            if (!online::PasteText(&pasted) || online::ReadCode(pasted).empty()) {  // (an address is only taken where it is typed)
                return "There's no code on the clipboard.";
            }
            portStateSyncJoin(pasted.c_str());
            return nullptr;
        case ID_INVITE:
            if (portOnlineTakeInvite(text, sizeof(text)) != 0) {
                portStateSyncJoin(text);
            }
            return nullptr;
        case ID_RESUME:
            portStateSyncResume();
            return nullptr;
        case ID_RETRY:
            portStateSyncRetry();
            return nullptr;
        case ID_CLOSE:
            portStateSyncLeave();
            return nullptr;
        case ID_CODE:
            return online::CopyText(online::GetRoom().getCode()) ? "Copied: send it to your friends (Online, Join by code)." : "Couldn't copy it.";
        case ID_LINK:
            return portStateSyncInviteLink(text, sizeof(text)) && online::CopyText(text) ? "Copied: send the link, and a click on it opens Paper Cut on this room."
                                                                                        : "Couldn't copy it.";
        case ID_QR:
            if (portStateSyncInviteLink(text, sizeof(text))) {
                codecard::openPage("QR code", text);
            }
            return nullptr;
        case ID_NEW:
            portStateSyncLeave();
            portStateSyncHost(0, 0);
            return nullptr;
        case ID_COME:
            online::ComeAlong();
            return nullptr;
        case ID_EVERYONE:
            return online::SendCall(online::CALL_EVERYONE, -1, &why) ? "Asked." : why;
        case ID_LEAVE:
        case ID_END:
            online::GetRoom().setNext(id == ID_END ? -1 : 0);
            portStateSyncLeave();
            return nullptr;
        case ID_JOIN_ADDRESS: {
            const char* const last = portOnlineMenuLastTyped();
            portPauseTextOpen("Address", strpbrk(last, ".:") != nullptr ? last : "", 60, PORT_PAUSE_CHARS_ADDRESS, OnAddress);
            return nullptr;
        }
        case ID_HOST_ADDRESS:
            if (!pce::features::IsInGame()) {
                return "Load a file first: the others play your adventure with you.";
            }
            portStateSyncHost(1, portOnlineMenuPort());
            return nullptr;
        case ID_PORT:
            portPauseTextOpen("Port", std::to_string(portOnlineMenuPort()).c_str(), 5, "0123456789", OnPort);
            return nullptr;
        case ID_NAME:
            portPauseTextOpen("Your name", portOnlineMenuName(), 24, PORT_PAUSE_CHARS_NAME, OnName);
            return nullptr;
        case ID_REFRESH:
            portStateSyncListRefresh();
            return nullptr;
        default:
            break;
    }
    if (id >= ID_BEFORE) {
        s_Page = PAGE_HOME;
        return portFriendsPlayAgain(id - ID_BEFORE, &why) ? nullptr : why;
    }
    if (id >= ID_PALS) {
        PortPal pal;
        s_Page = PAGE_HOME;
        return !portPalAt(id - ID_PALS, &pal) || portPalPlay(pal.id, &why) ? nullptr : why;
    }
    if (id >= ID_LISTED) {
        char name[64];
        int players = 0;
        return portOnlineMenuListGet(id - ID_LISTED, text, sizeof(text), name, sizeof(name), &players) ? JoinListed(text) : nullptr;
    }
    if (id >= ID_LAN) {
        PortLanRoom room;
        return portLanFindGet(id - ID_LAN, &room) ? JoinListed(room.where) : nullptr;
    }
    if (id >= ID_PERSONS) {
        s_Seat = id - ID_PERSONS;
        s_Page = PAGE_PLAYER;
        return nullptr;
    }
    if (id >= ID_SEATS) {
        online::SetWantsOwnMario(id == ID_SEATS);
        online::AskCharacter(id - ID_SEATS);
        return id == ID_SEATS + 1 ? "Asked: the swap happens once they say yes." : nullptr;
    }
    if (id >= ID_PAGES) {
        s_Page = static_cast<Page>(id - ID_PAGES);
        return nullptr;
    }
    return ChoosePlayer(id);
}

const PortPauseForm FORM = {"General", "Online room", GetRows, Choose, 0};
const bool s_IsAdded = (portPauseAddForm(&FORM), true);

/** The first title offers the room in which the program closed without leaving it at once, as Paper Cut's does. */
pce::features::EachFrame s_FirstTitle([] {
    static bool s_HasLooked = false;
    if (!s_HasLooked) {
        s_HasLooked = true;
        if (portStateSyncResumeOffer(nullptr, 0, nullptr) != 0) {
            portTitleOpenMultiplayer();
        }
    }
});

}  // namespace
