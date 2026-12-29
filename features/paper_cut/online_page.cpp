// Settings > Multiplayer > Play online: rooms opened and joined, the friends, and who is in the room. Paper Cut has this in
// its Start menu, which this game's can't take in; the rooms, friends and failures themselves are its own code
// (port/statesync.h, port/friends.h, port/online_menu.h, port/online_fail.h).
#include <imgui.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "online/online.h"
#include "online/party_page.h"
#include "online_calls.h"
#include "online_rules.h"
#include "online_seats.h"
#include "online_rows.h"
#include "port/button_markup.h"
#include "port/update_check.h"
#include "port/friends.h"
#include "port/hub.h"
#include "port/notes.h"
#include "port/labs.h"
#include "port/letters.h"
#include "port/lan_find.h"
#include "port/online_direct.h"
#include "port/online_fail.h"
#include "port/online_menu.h"
#include "port/online_social.h"
#include "port/online_status.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "code_cards.h"
#include "shared/shared.h"
#include "world_letters.h"

extern "C" int portOnlinePeekInvite(char* out, size_t size);  // settings/features/invite.cpp
extern "C" int portOnlineTakeInvite(char* out, size_t size);

namespace {

namespace online = pce::online;

// What a button does happens in the game's next frame, not while the page is being drawn.
std::mutex s_Mutex;
std::vector<std::function<void()>> s_Asked;
std::string s_Answer;  // the last button's, already translated

void Do(std::function<void()> action) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Asked.push_back(std::move(action));
}

/** `text` is English, "" for none. */
void Answer(const char* text) { s_Answer = text != nullptr && text[0] != '\0' ? portTr(text) : ""; }

pce::features::EachFrame s_Frame([] {
    std::vector<std::function<void()>> asked;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        asked.swap(s_Asked);
    }
    for (const std::function<void()>& action : asked) {
        action();
    }
});

bool Button(const char* label) { return portui::button(portTrLabel(label)); }

void SameLineButton(const char* label) { portui::sameLineOrButton(portTrLabel(label)); }

/** A button that has to be pressed twice. */
bool SureButton(const char* label) {
    static ImGuiID s_Pressed = 0;
    const ImGuiID id = ImGui::GetID(label);
    if (s_Pressed != id) {
        if (Button(label)) {
            s_Pressed = id;
        }
        return false;
    }
    ImGui::PushID("sure");
    const bool isPressed = Button("Sure?");
    ImGui::PopID();
    s_Pressed = isPressed ? 0 : s_Pressed;
    return isPressed;
}

void Copy(const std::string& text, const char* done) { Answer(online::CopyText(text) ? done : "Couldn't copy it."); }

void Join(const std::string& code, bool isFromList) {
    Do([code, isFromList] {
        if (isFromList) {
            portDirectFoundListed(code.c_str());
        }
        portStateSyncJoin(code.c_str());
    });
}

// --- Outside of a room ---

void DrawFailure() {
    if (portStateSyncPhase() != PORT_SYNC_FAILED) {
        return;
    }
    const int kind = portOnlineFailNow();
    char title[200], hint[400];
    portOnlineFailText(kind, portStateSyncNote(), 0, title, sizeof(title), hint, sizeof(hint));
    ImGui::TextWrapped("%s", title);
    portui::hintText(hint);
    if (portOnlineRefusedNewer()) {
        if (Button("Check for updates##online")) {
            portUpdateCheckNow();
        }
        SameLineButton("Back##online");
    }
    if (portStateSyncOn() && portOnlineFailRetry(kind)) {
        if (Button("Try again##online")) {
            Do([] { portStateSyncRetry(); });
        }
        SameLineButton("Back##online");
    }
    if (Button("Back##online")) {
        Do([] { portStateSyncLeave(); });
    }
    ImGui::Separator();
}

void DrawName() {
    static char s_Name[17];  // (as many as the others are shown)
    static bool s_IsTyped = false;
    if (!s_IsTyped) {
        snprintf(s_Name, sizeof(s_Name), "%s", portOnlineMenuName());
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    ImGui::InputText(portTrLabel("Your name##online"), s_Name, sizeof(s_Name));
    s_IsTyped = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        portOnlineMenuSetName(s_Name);
    }
}

void DrawJoin() {
    static char s_Code[64];
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        snprintf(s_Code, sizeof(s_Code), "%s", portOnlineMenuLastTyped());
    }
    const ImGuiInputTextFlags flags = portStreamerMode() ? ImGuiInputTextFlags_Password : ImGuiInputTextFlags_CharsUppercase;
    if (const std::string last = portOnlineMenuLastTyped(); !online::ReadCode(last).empty()) {
        if (Button("Last room##online")) {
            Join(last, false);
        }
        if (portStreamerMode() == 0) {
            ImGui::SameLine();
            ImGui::TextUnformatted(last.c_str());
        }
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    const bool isEntered = ImGui::InputTextWithHint(portTrLabel("Room code##online"), "K7P2-QX9M", s_Code, sizeof(s_Code),
                                                    flags | ImGuiInputTextFlags_EnterReturnsTrue);
    if (Button("Join by code##online") || isEntered) {
        Join(s_Code, false);
    }
    SameLineButton("Paste##online");
    if (Button("Paste##online")) {
        char code[32];
        if (portOnlineMenuPaste(code, sizeof(code))) {
            snprintf(s_Code, sizeof(s_Code), "%s", code);
        } else {
            Answer("A room code has 8 letters and numbers.");
        }
    }
    static char s_Address[64];
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    const bool isAddressEntered = ImGui::InputTextWithHint(portTrLabel("Address##online"), "192.168.0.2:47700", s_Address, sizeof(s_Address),
                                                           flags | ImGuiInputTextFlags_EnterReturnsTrue);
    if ((Button("Join by address...##online") || isAddressEntered) && strpbrk(s_Address, ".:") != nullptr) {
        Do([address = std::string(s_Address)] { portStateSyncJoin(address.c_str()); });
    }
    portui::hint("Type the host's address (and :port when it isn't 47700).");
}

void DrawResume() {
    char host[SS_NAME];
    int isHosted = 0;
    if (!portStateSyncResumeOffer(host, sizeof(host), &isHosted)) {
        return;
    }
    portui::hint(isHosted ? "The game closed while you hosted: the same code, and your friends come back to their seats."
                          : "The game closed while you were in this room: back in it, in your seat.");
    const char* const label = isHosted ? "Open your room again##online" : "Rejoin the room##online";
    if (Button(label)) {
        Do([] { portStateSyncResume(); });
    }
    SameLineButton("Forget that room##online");
    if (Button("Forget that room##online")) {
        portStateSyncResumeForget();
    }
}

void DrawLast(long long last) {
    if (last <= 0) {
        return;
    }
    const long long days = (static_cast<long long>(time(nullptr)) - last) / 86400;
    ImGui::SameLine();
    if (days <= 0) {
        ImGui::TextDisabled("%s", portTr("Played today"));
    } else if (days == 1) {
        ImGui::TextDisabled("%s", portTr("Played yesterday"));
    } else {
        ImGui::TextDisabled(portTr("Played %d days ago"), static_cast<int>(days));
    }
}

/** "Friend 2" while the player streams. */
std::string GetFriendName(const char* name, int number) {
    char text[64];
    if (!portStreamerMode()) {
        return name;
    }
    snprintf(text, sizeof(text), portTr("Friend %d"), number);
    return text;
}

/** How it goes with "Play with ...". */
void DrawCall() {
    PortPal who;
    int seconds = 0;
    const int state = portPalPlayState(&who, &seconds);
    if (state == PORT_PLAY_IDLE) {
        return;
    }
    const std::string name = GetFriendName(who.name, 1);
    if (state == PORT_PLAY_TRYING) {
        ImGui::Text(portTr("Looking for %s..."), name.c_str());
    } else if (state == PORT_PLAY_WAIT) {
        ImGui::Text(portTr("Asking again in %d seconds."), seconds);
    } else if (state == PORT_PLAY_STRANGER) {
        portui::hint("Someone else opened it. You weren't let into their game.");
    } else {
        portui::hint(portPalPlayWhy()[0] != '\0' ? portPalPlayWhy() : "Open the room and they can come in, or wait for them.");
        if (Button("Open the room##online")) {
            Do(portPalPlayOpen);
        }
        SameLineButton("Wait##online");
        if (Button("Wait##online")) {
            Do(portPalPlayWait);
        }
    }
    if (Button("Stop##online")) {
        Do(portPalPlayStop);
    }
}

void DrawFriends() {
    portui::heading("Friends");
    DrawCall();
    if (portPalCount() == 0 && portFriendsCount() == 0) {
        portui::hint("No friends yet. In a room: Players, choose them, then Add as friend.");
        return;
    }
    PortPal pal;
    for (int i = 0; portPalAt(i, &pal); i++) {
        ImGui::PushID(static_cast<int>(pal.id));
        ImGui::TextUnformatted(GetFriendName(pal.name, i + 1).c_str());
        DrawLast(pal.last);
        const uint32_t id = pal.id;
        if (!pal.friendly) {
            portui::hint("Not finished");
        } else if (Button("Play together##pal")) {
            Do([id] {
                const char* why = "";
                Answer(portPalPlay(id, &why) ? "" : why);
            });
        }
        SameLineButton(pal.muted ? "Unmute##pal" : "Mute##pal");
        if (Button(pal.muted ? "Unmute##pal" : "Mute##pal")) {
            portPalMute(id, !pal.muted);
        }
        SameLineButton("Remove friend##pal");
        if (SureButton("Remove friend##pal")) {
            Do([id] { portPalRemove(id); });
        }
        ImGui::PopID();
    }
    if (portFriendsCount() == 0) {
        return;
    }
    ImGui::TextDisabled("%s", portTr("Played before"));
    for (int i = 0; i < portFriendsCount(); i++) {
        char name[64], code[16];
        int isHosted = 0;
        if (!portFriendsGet(i, name, sizeof(name), code, sizeof(code), &isHosted)) {
            break;
        }
        ImGui::PushID(1000 + i);
        ImGui::TextUnformatted(GetFriendName(name, portPalCount() + i + 1).c_str());
        const char* const label = isHosted ? "Open your room again##before" : "Join their room##before";
        SameLineButton(label);
        if (Button(label)) {
            Do([i] {
                const char* why = "";
                Answer(portFriendsPlayAgain(i, &why) ? "" : why);
            });
        }
        if (portOnlineMenuHasRelay() && portLettersCanWrite(i)) {
            SameLineButton("Write a letter...##before");
            if (Button("Write a letter...##before")) {
                Do([i] { OpenLetterPaper(i); });
            }
        }
        char link[128];
        if (portFriendsInviteLink(i, link, sizeof(link))) {
            SameLineButton("Copy invite link##before");
            if (Button("Copy invite link##before")) {
                Copy(link, "Copied: send the link, and a click on it opens Paper Cut on this room.");
            }
        }
        SameLineButton("Forget##before");
        const bool isForgotten = Button("Forget##before");
        ImGui::PopID();
        if (isForgotten) {
            portFriendsForget(i);
            break;
        }
    }
}

void DrawRooms() {
    if (portLabOn("lan_find")) {
        portui::heading("On this network");
        portLanFindListen();
        PortLanRoom room;
        if (portLanFindCount() == 0) {
            portui::hint("No rooms on this network");
        }
        for (int i = 0; portLanFindGet(i, &room); i++) {
            ImGui::PushID(i);
            if (portStreamerMode() || room.name[0] == '\0') {
                ImGui::Text(portTr("Room on this network %d"), i + 1);
            } else {
                ImGui::TextUnformatted(room.name);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%d/%d", room.players, room.max);
            if (!room.ok) {
                portui::hint("Another version of Paper Cut or of the game: it can't be joined from here.");
            } else {
                SameLineButton("Join##lan");
                if (Button("Join##lan")) {
                    Join(room.where, true);
                }
            }
            ImGui::PopID();
        }
    }
    portui::heading("Open rooms");
    const int state = portOnlineMenuListState();
    if (Button(state == PORT_ROOM_LIST_NONE ? "Look for open rooms##online" : "Refresh##online")) {
        portStateSyncListRefresh();
    }
    if (state == PORT_ROOM_LIST_LOADING) {
        portui::hint("Looking for rooms...");
    } else if (state == PORT_ROOM_LIST_FAILED || state == PORT_ROOM_LIST_OLD_RELAY) {
        portui::hint("The relay isn't answering right now: try again later.");
    } else if (state == PORT_ROOM_LIST_READY) {
        if (portOnlineMenuListOnline() >= 0) {
            ImGui::TextDisabled(portTr("Players online: %d"), portOnlineMenuListOnline());
        }
        if (portOnlineMenuListCount() == 0) {
            portui::hint("No open rooms right now. Host one with List my room on.");
        }
        char code[16], name[64];
        int players = 0;
        for (int i = 0; portOnlineMenuListGet(i, code, sizeof(code), name, sizeof(name), &players); i++) {
            ImGui::PushID(100 + i);
            ImGui::TextUnformatted(portStreamerMode() ? portTr("A player") : name);
            ImGui::SameLine();
            ImGui::TextDisabled("%d/%d", players, portOnlineMenuListMax(i));
            SameLineButton("Join##listed");
            if (Button("Join##listed")) {
                Join(code, true);
            }
            ImGui::PopID();
        }
    }
}

void DrawHubs() {
    if (!portLabOn("hub")) {
        return;
    }
    portui::heading("Hub lobbies");
    portui::hint("Pick a place to walk with other players. Each of you plays their own game.");
    const int state = portHubState();
    if (state == PORT_HUB_OFF || state == PORT_HUB_FAILED) {
        // (the trophies are in Mario's house: online_hub.cpp)
        for (const int place : {PORT_HUB_ROGUEPORT, PORT_HUB_GLITZVILLE, PORT_HUB_TROPHY_ROOM}) {
            ImGui::PushID(place);
            if (Button(portHubPlaceName(place))) {
                Do([place] {
                    const char* why = "";
                    Answer(portHubJoin(place, &why) ? "Joining the hub: walk there to meet the others (they see you once you're on its streets)."
                                                    : why);
                });
            }
            ImGui::PopID();
        }
        if (portHubNote()[0] != '\0') {
            portui::hint(portHubNote());
        }
        return;
    }
    if (state == PORT_HUB_JOINING) {
        ImGui::TextUnformatted(portTr("Joining the hub..."));
    } else {
        ImGui::Text(portTr("In %s's hub: %d walking, %d on this map."), portTr(portHubPlaceName(portHubPlace())), portHubWalkers(),
                    portHubNearby());
        portui::hint(portHubOnStreets() ? "You're in this hub: the others on this map are drawn where they walk."
                                        : "You're in this hub: walk to its streets to meet the others.");
        for (int i = 0; i < PORT_HUB_EMOTES; i++) {
            if (i % 4 != 0) {
                SameLineButton(portHubEmoteName(i));
            }
            if (Button(portHubEmoteName(i))) {
                Do([i] {
                    const char* why = "";
                    Answer(portHubEmote(i, &why) ? "" : why);
                });
            }
        }
        for (int i = 0; i < PORT_HUB_PHRASES; i++) {
            int phrase = 0, word = 0;
            char text[160];
            portHubPhraseOf(i, &phrase, &word);
            portNoteText(phrase, word, 0, text, sizeof(text));
            ImGui::PushID(200 + i);
            if (portui::button(text)) {
                Do([phrase, word] {
                    const char* why = "";
                    Answer(portHubSay(phrase, word, &why) ? "" : why);
                });
            }
            ImGui::PopID();
        }
    }
    if (Button("Leave the hub##online")) {
        Do(portHubLeave);
    }
}

/** A friend's link that was opened, offered here as well: on the title nobody is asked about it. */
void DrawInvite() {
    char code[16];
    if (portOnlinePeekInvite(code, sizeof(code)) == 0) {
        return;
    }
    if (Button("Join the invite's room##online")) {
        char taken[16];
        if (portOnlineTakeInvite(taken, sizeof(taken)) != 0) {
            Join(taken, false);
        }
    }
    SameLineButton("Not now##invite");
    if (Button("Not now##invite")) {
        portOnlineTakeInvite(code, sizeof(code));
    }
    ImGui::Separator();
}

/** The party games, once their row in Labs is on. */
void DrawParty() {
    if (portLabOn("online_party") == 0 || !pce::features::IsInGame()) {
        return;
    }
    if (Button("Party...##online")) {
        Do([] { online::OpenPartyPage(); });
    }
    portui::hint("Versus, the raid boss, a boss rush, the quiz, card duels, bingo or a dungeon master: everyone goes straight in, no save needed.");
}

void DrawOutside() {
    if (!portOnlineMenuHasRelay()) {
        portui::hint("This build has no online service.");
        return;
    }
    DrawFailure();
    DrawInvite();
    DrawName();
    DrawResume();
    if (pce::features::IsInGame()) {  // (on the title there is no adventure yet that others could come to)
        if (Button("Host a room##online")) {
            Do([] { portStateSyncHost(0, 0); });
        }
        bool isListed = portOnlineMenuListMine() != 0;
        ImGui::SameLine();
        if (ImGui::Checkbox(portTrLabel("List my room##online"), &isListed)) {
            portOnlineMenuSetListMine(isListed ? 1 : 0);
        }
        portui::hint("Opens a room with a code to give your friends: up to four play.");
        if (Button("Host by address##online")) {
            Do([] { portStateSyncHost(1, portOnlineMenuPort()); });
        }
        static int s_Port = portOnlineMenuPort();
        SameLineButton("Port##online");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::InputInt(portTrLabel("Port##online"), &s_Port, 0);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            portOnlineMenuSetPort(s_Port);
            s_Port = portOnlineMenuPort();
        }
        portui::hint("Waits on your port: on the same network, or with the port forwarded or a VPN.");
    }
    DrawJoin();
    DrawParty();
    DrawFriends();
    DrawRooms();
    DrawHubs();
}

// --- In a room ---

uint32_t s_SameAs = 0;  // the visit of whom the question is about

void AddFriend(int player, uint32_t instead) {
    const char* why = "";
    const bool isAsked = portFriendsAdd(player, instead, &why) != 0;
    Answer(isAsked ? "Asked: it's done once they say yes too." : why);
}

void DrawPlayer(int player, int seat) {
    online::Room& room = online::GetRoom();
    const online::Player& one = room.getPlayer(seat);
    ImGui::PushID(player);
    char name[64];
    portStateSyncPlayerNameShown(player, name, sizeof(name));
    const u32 color = online::GetSeatColor(seat);
    ImGui::TextColored(ImVec4((color >> 24) / 255.0f, (color >> 16 & 0xff) / 255.0f, (color >> 8 & 0xff) / 255.0f, 1.0f), "%dP", player);
    ImGui::SameLine();
    ImGui::TextUnformatted(name);
    if (const char* const title = portStateSyncPlayerTitleShown(player); title[0] != '\0') {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", portTr(title));
    }
    if (seat == 0) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", portTr("The host"));
    }
    if (online::GetCharacter(seat) == online::WATCHER) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", portTr("Watching"));
    }
    if (seat == room.getSeat()) {
        ImGui::PopID();
        return;
    }
    ImGui::SameLine();
    if (!one.isConnected) {
        ImGui::TextDisabled("%s", portTr("Reconnecting..."));
    } else if (room.isHost() || seat == 0) {
        ImGui::TextDisabled("%s, %d ms", portTr(portOnlineWay(player)), one.ping);
    }
    switch (portFriendsAddState(player)) {
        case PORT_ADD_THEY:
        case PORT_ADD_CAN:
            if (Button(portFriendsAddState(player) == PORT_ADD_THEY ? "They asked: add as friend##player" : "Add as friend##player")) {
                if (portFriendsSameName(player) != 0) {
                    s_SameAs = online::GetRoom().getPlayer(seat).id;  // a friend of that name is there already: a new device, or another person?
                } else {
                    Do([player] { AddFriend(player, 0); });
                }
            }
            if (s_SameAs != 0 && s_SameAs == one.id) {
                portui::hint("Someone of that name is on your list already. Is it the same person?");
                const bool isSame = Button("Yes, the same person##player");
                portui::hint("The one on your list is replaced by this one.");
                const bool isOther = Button("No, someone else##player");
                portui::hint("Both are on your list.");
                if (isSame || isOther) {
                    s_SameAs = 0;
                    Do([player, isSame] { AddFriend(player, isSame ? portFriendsSameName(player) : 0); });
                }
            }
            break;
        case PORT_ADD_ASKED:
            portui::hint("Asked. It's done once they say yes too.");
            break;
        case PORT_ADD_FRIENDS:
            portui::hint("Both are on your list.");
            break;
        case PORT_ADD_GUESTS:
            portui::hint("Friends are made between a host and a guest: do it when one of you hosts.");
            break;
        default:
            break;
    }
    if (online::CanHandFile(seat) && SureButton("Send saves...##player")) {
        Do([seat] { online::HandFile(seat); });
    }
    if (online::GetWatchedSeat() == seat) {
        if (Button("Stop watching##player")) {
            Do([] { online::WatchBattle(-1); });
        }
    } else if (online::CanWatchBattle(seat) && Button("Watch##player")) {
        Do([seat] { online::WatchBattle(seat); });
    }
    for (const auto& call : {std::make_pair(online::CALL_COME, "Come to me##player"), std::make_pair(online::CALL_GO, "Go to them##player")}) {
        const char* why = nullptr;
        if (online::CanCall(call.first, seat, &why)) {
            if (Button(call.second)) {
                Do([call, seat] {
                    const char* reason = "";
                    Answer(online::SendCall(call.first, seat, &reason) ? "" : reason);
                });
            }
            SameLineButton("Go to them##player");
        }
    }
    const bool isMuted = portFriendsMuted(player) != 0;
    if (Button(isMuted ? "Unmute##player" : "Mute##player")) {
        portFriendsMutePlayer(player, !isMuted);
    }
    if (room.isHost()) {
        if (online::GetCharacter(seat) != 0 && online::GetCharacter(seat) != online::WATCHER && Button("Swap seats##player")) {
            Do([seat] { Answer(online::TradeWith(seat) ? "" : "Not now: once everyone can walk again."); });
        }
        if (portLabOn("handoff")) {
            SameLineButton("Pass the room##player");
            if (SureButton("Pass the room##player")) {
                Do([seat] { online::GetRoom().passTo(seat); });
            }
        }
        SameLineButton("Remove##player");
        if (SureButton("Remove##player")) {
            Do([player] { portStateSyncRemove(player); });
        }
        SameLineButton("Remove and close##player");
        if (SureButton("Remove and close##player")) {
            Do([player] { portFriendsRemoveClose(player); });
        }
    }
    ImGui::PopID();
}

/** How the room's rules differ from this player's own. */
void DrawRules() {
    if (online::GetRoom().isHost() || !online::IsWorldShared()) {
        return;
    }
    const std::vector<online::RuleDifference> rules = online::GetRuleDifferences();
    if (!ImGui::TreeNode(portTrLabel("Rules##online"))) {
        return;
    }
    if (rules.empty()) {
        ImGui::TextDisabled("%s", portTr("Same rules as yours."));
    } else {
        ImGui::TextDisabled("%s", portTr("Yours, then the host's"));
        for (const online::RuleDifference& rule : rules) {
            ImGui::TextWrapped("%s: %s > %s", online::GetRuleName(rule.key).c_str(), online::GetRuleValue(rule.key, rule.own).c_str(),
                               online::GetRuleValue(rule.key, rule.host).c_str());
        }
        portui::hint("The room plays on the host's while you're in it; yours come back when you leave.");
    }
    ImGui::TreePop();
}

/** Leaving. A host with guests says who goes on with the room, or that it ends for all of them. */
void DrawLeave() {
    online::Room& room = online::GetRoom();
    const auto leave = [&room](int next) {
        Do([&room, next] {
            room.setNext(next);
            portStateSyncLeave();
        });
    };
    if (!room.isHost() || !online::IsTogether() || !portLabOn("handoff")) {
        if (SureButton("Leave the room##online")) {
            leave(0);
        }
        return;
    }
    if (!ImGui::TreeNode(portTrLabel("Leave the room##online"))) {
        return;
    }
    portui::hint("They host from here and everyone else plays on; you leave the room.");
    for (int seat = 1; seat < online::MAX_PLAYERS; seat++) {
        if (room.getPlayer(seat).isConnected) {
            const std::string label = pce::shared::ToUtf8(online::GetShownName(seat)) + "##next" + std::to_string(seat);
            if (SureButton(label.c_str())) {
                leave(seat);
            }
        }
    }
    if (SureButton("End the room for everyone##online")) {
        leave(-1);
    }
    portui::hint("Each of you goes on alone from here, with everything you have now.");
    ImGui::TreePop();
}

void DrawInside() {
    online::Room& room = online::GetRoom();
    char line[256];
    if (portOnlineJoinLine(line, sizeof(line))) {
        ImGui::TextUnformatted(line);
        if (portOnlineJoinAdvice() != nullptr) {
            portui::hint(portOnlineJoinAdvice());
        }
    } else if (room.getPhase() == online::Room::PHASE_RECONNECTING) {
        ImGui::TextUnformatted(portTr("Reconnecting..."));
        portui::hint("The same room comes back by itself: your friends keep their seats.");
        if (room.isHost() && SureButton("Start a new room##online")) {
            Do([] {
                portStateSyncLeave();
                portStateSyncHost(0, 0);
            });
        }
    } else {
        ImGui::TextUnformatted(portTr(online::IsTogether() ? "Playing together online." : "Room open: waiting for friends."));
    }
    char busy[256];
    if (portOnlineBusyLine(busy, sizeof(busy))) {
        portui::hintText(busy);
    }
    const std::string code = room.getCode();
    if (!code.empty()) {
        ImGui::Text("%s: %s", portTr("Room code"), pce::shared::ToUtf8(online::GetShownCode(code)).c_str());
        if (Button("Copy room code##online")) {
            Copy(code, "Copied: send it to your friends (Online, Join by code).");
        }
        char link[128];
        if (portStateSyncInviteLink(link, sizeof(link))) {
            SameLineButton("Copy invite link##online");
            if (Button("Copy invite link##online")) {
                Copy(link, "Copied: send the link, and a click on it opens Paper Cut on this room.");
            }
            if (!portStreamerMode()) {
                // (a phone's camera reads the link, and the game opens on this room)
                codecard::button("invite", [text = std::string(link)] { return text; });
            }
        }
    }
    if (room.isInRoom()) {
        portui::heading("Players");
        for (int seat = 0; seat < online::MAX_PLAYERS; seat++) {
            if (room.getPlayer(seat).isHere) {
                DrawPlayer(seat + 1, seat);
            }
        }
        const char* why = nullptr;
        if (online::CanCall(online::CALL_EVERYONE, -1, &why)) {
            if (Button("Call everyone##online")) {
                Do([] {
                    const char* reason = "";
                    Answer(online::SendCall(online::CALL_EVERYONE, -1, &reason) ? "" : reason);
                });
            }
            portui::hint("Everyone is asked to come to you.");
        } else if (why != nullptr) {
            portui::hint(why);
        }
        if (online::CanComeAlong() && Button("Play along##online")) {
            Do([] { online::ComeAlong(); });
        }
        if (!room.isHost() && online::IsWorldShared()) {
            // Mario of one's own, or somebody of the host's game (Paper Cut's seats).
            const char* const names[] = {"A Mario of my own##seat", "The host's Mario (the host is asked)##seat", "The partner, or Luigi##seat", "Player 3's companion##seat", "Player 4's companion##seat", "Nobody: only watch##seat"};
            const int characters[] = {0, 1, 2, 3, 4, online::WATCHER};
            portui::heading("Who I play");
            for (int i = 0; i < 6; i++) {
                const bool isMine = online::GetCharacter(room.getSeat()) == characters[i];
                if (ImGui::RadioButton(portTrLabel(names[i]), isMine) && !isMine) {
                    Do([character = characters[i]] {
                        online::SetWantsOwnMario(character == 0);
                        online::AskCharacter(character);
                    });
                }
            }
            portui::hint("In the host's game you see it with the host's camera, and what you do is done there.");
        }
        if (room.isHost()) {
            DrawParty();
        } else {
            portui::hint("The host chooses what you play: you go straight in.");
        }
        DrawRules();
        if (room.isHost()) {
            bool isShut = portFriendsDoorShut() != 0;
            if (ImGui::Checkbox(portTrLabel("Keep new players out##online"), &isShut)) {
                portFriendsDoorSet(isShut ? 1 : 0);
            }
            bool isOwn = online::IsEachInOwnGame();
            if (portLabOn("online_own") && ImGui::Checkbox(portTrLabel("Each in their own game##online"), &isOwn)) {
                Do([isOwn] { online::SetEachInOwnGame(isOwn); });
            }
        }
        DrawFriends();
    }
    DrawLeave();
}

void Draw(int) {
    if (portStateSyncOn() && portStateSyncPhase() != PORT_SYNC_FAILED) {
        DrawInside();
    } else {
        DrawOutside();
    }
    if (!s_Answer.empty()) {
        portui::hintText(s_Answer.c_str());
    }
    bool isClear = online::ArePlayersClear();
    if (ImGui::Checkbox(portTrLabel("See-through players##online"), &isClear)) {
        Do([isClear] { online::SetPlayersClear(isClear); });
    }
    portui::hint("The other players are drawn see-through, so they never hide you or the way ahead.");
    bool isStreaming = portStreamerMode() != 0;
    if (ImGui::Checkbox(portTrLabel("Streamer mode##online"), &isStreaming)) {
        portStreamerSetMode(isStreaming ? 1 : 0);
    }
    portui::hint("Room codes, addresses and other players' names are never on screen: invite with Copy invite link.");
}

/** Paper Cut's help on playing together, its two halves. */
void DrawHelp(int) {
    static const char* const COUCH[] = {
        "Press {PADSTART} on a controller to join: it takes the next free seat.",
        "1P is Mario, 2P the partner (Luigi in Brothers mode), 3P and 4P companions.",
        "Players 2-4's {START} opens their own card: character, Who's who, emotes, controls.",
        "Mario's {START} opens the full Start menu and pauses everyone.",
        "Hold {Z} for the emote wheel: the stick points, let go to show it.",
        "Who's who swaps seats, at the next calm moment.",
        "No one of yours in a battle? You're in the audience: cheer, and throw gifts or rocks.",
        "The camera follows Mario: anyone who wanders off comes back to his side.",
    };
    static const char* const ONLINE[] = {
        "Host a room here: you get a code to read out.",
        "Join by code: type your friend's code.",
        "The host's rules: everyone plays the host's adventure and settings; the host is Mario.",
        "Your game keeps a copy of the host's save: keep it as a file of your own next time.",
        "Leave the room any time: each of you goes on alone with what you have.",
    };
    portui::heading("On one screen");
    for (const char* line : COUCH) {
        ImGui::TextWrapped("%s", portButtonsUi(portTr(line)));
    }
    portui::heading("Online");
    for (const char* line : ONLINE) {
        ImGui::TextWrapped("%s", portButtonsUi(portTr(line)));
    }
}

/** Below Relay playthrough: who played which part of the file. */
void DrawRelay(int) {
    static const pce::paper_cut::Row s_IsOn("relay_play", 0);
    if (s_IsOn == 0) {
        return;
    }
    for (const std::u16string& line : online::GetRelayLines()) {
        ImGui::TextWrapped("%s", pce::shared::ToUtf8(line).c_str());
    }
}

const bool s_IsAdded = [] {
    portSettingsSetBelow("relay_play", DrawRelay);
    // Multiplayer > Online rooms > Online room: the place of Paper Cut's own section (online_leave.cpp), which only leaves a
    // room, as the rest is in its Start menu. On the title, too: a friend's room can be joined without a file.
    portSettingsAddSection("General", "Online room",
                           "Host a room or join one: by code, from the room list, or with a friend. Guests play the host's "
                           "adventure together, or each their own.",
                           0, Draw, "online room leave quit disconnect host join code friends invite list players streamer mode multiplayer play together");
    portSettingsAddSection("General", "How multiplayer works", "On one screen and online: joining, the seats, the cards, the audience, rooms and codes.", 0,
                           DrawHelp, "help multiplayer how works seats cards audience rooms codes join co-op online");
    return true;
}();

}  // namespace
