// The room this game is in: opened and left here, brought up to date in every frame, its comings and goings told.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <map>

#include "framework/package.h"
#include "garble.h"
#include "hud/hud.h"
#include "net/services.h"
#include "mod_check.h"
#include "online.h"
#include "port/friends.h"
#include "port/online.h"
#include "port/online_direct.h"
#include "port/online_menu.h"
#include "port/online_social.h"
#include "port/players.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"

namespace pce {
namespace online {
namespace {

const char MEMORY_FILE[] = "online.txt";

Room s_Room;
std::map<uint8_t, std::vector<void (*)(const Room::Message&)>>& GetListeners() {
    static auto* listeners = new std::map<uint8_t, std::vector<void (*)(const Room::Message&)>>;
    return *listeners;
}

/** Messages that came while the game stood still for one of another type (PumpRoom). */
std::vector<Room::Message> s_Deferred;
int s_PumpedType = -1;

/** What is known of each place, to tell who came and went. */
Player s_Known[MAX_PLAYERS];
int s_KnownVersion = -1;
Room::Phase s_KnownPhase = Room::PHASE_NONE;

std::map<std::string, std::string>& GetMemories() {
    static std::map<std::string, std::string>* memories = [] {
        auto* result = new std::map<std::string, std::string>;
        std::vector<std::string> lines;
        tools::ReadLines(MEMORY_FILE, &lines);
        for (const std::string& line : lines) {
            const size_t equals = line.find('=');
            if (equals != std::string::npos) {
                (*result)[line.substr(0, equals)] = line.substr(equals + 1);
            }
        }
        return result;
    }();
    return *memories;
}

Room::Settings GetSettings() {
    Room::Settings settings;
    settings.name = GetOwnName();
    settings.build = BUILD;
    settings.mods = GetModList();
    settings.title = portStateSyncTitleOwn();
    return settings;
}

double s_AwayAt = 0.0;  // StepAway

void TellChanges() {
    if (s_KnownPhase != s_Room.getPhase()) {
        const Room::Phase before = s_KnownPhase;
        s_KnownPhase = s_Room.getPhase();
        if (s_KnownPhase == Room::PHASE_FAILED) {
            tools::Notify(features::ToWide(portOnlineNoteTr(s_Room.getNote().c_str(), 0)));
        } else if (s_KnownPhase == Room::PHASE_NONE && before != Room::PHASE_FAILED) {
            tools::Notify(hud::GetText("ONLINE_END_LEFT"));
        } else if (s_KnownPhase == Room::PHASE_OPEN && before != Room::PHASE_RECONNECTING) {
            tools::Notify(s_Room.isHost() ? hud::GetText("ONLINE_OPENED", {GetShownCode(s_Room.getCode())})
                                          : hud::GetText("ONLINE_JOINED"));
        } else if (s_KnownPhase == Room::PHASE_OPEN) {
            tools::Notify(hud::GetText("ONLINE_BACK_AGAIN"));
        }
    }
    if (s_KnownVersion == s_Room.getRosterVersion()) {
        return;
    }
    s_KnownVersion = s_Room.getRosterVersion();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const Player& player = s_Room.getPlayer(seat);
        Player& known = s_Known[seat];
        const bool isOther = player.isHere && seat != s_Room.getSeat();
        const auto isIn = [](const Player* players, uint32_t id) {
            return std::any_of(players, players + MAX_PLAYERS, [id](const Player& one) { return one.isHere && one.id == id; });
        };
        // (who only sits in another place now, as when another game goes on with the room, neither came nor left)
        if (known.isHere && s_Room.isInRoom() && !isIn(&s_Room.getPlayer(0), known.id)) {
            tools::Notify(hud::GetText("ONLINE_LEFT", {GetShownName(known.name, seat)}));
        }
        if (isOther && known.isHere && known.id == player.id && known.isAway != player.isAway) {
            char line[128];
            snprintf(line, sizeof(line), portTr(player.isAway ? "%s stepped away." : "%s is back."), shared::ToUtf8(GetShownName(seat)).c_str());
            tools::Notify(features::ToWide(line));
        }
        if (isOther && !isIn(s_Known, player.id)) {
            tools::Notify(hud::GetText("ONLINE_CAME", {GetShownName(seat)}));
        }
    }
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const Player& player = s_Room.getPlayer(seat);
        s_Known[seat] = player.isHere && seat != s_Room.getSeat() ? player : Player();
    }
}

void Take(const Room::Message& message) {
    if (s_PumpedType >= 0 && message.type != s_PumpedType) {
        s_Deferred.push_back(message);
        return;
    }
    const auto& listeners = GetListeners()[message.type];
    for (const Room::Message& broken : Garble(message)) {
        fprintf(stderr, "[garble] type %d, step %d, %d of %d bytes\n", broken.type, broken.bytes.empty() ? -1 : broken.bytes[0],
                static_cast<int>(broken.bytes.size()), static_cast<int>(message.bytes.size()));
        for (auto take : listeners) {
            take(broken);
        }
    }
    for (auto take : listeners) {
        take(message);
    }
}

/** PCE_ROOM=host, host:CODE for a room under that code, or a code to join: into a room without the menu, for tests with two games on one PC.
 * With PCE_ROOM_OWN the host's room is one of each in their own game. */
void StartFromEnvironment() {
    static bool s_IsDone = false;
    if (s_IsDone || !tools::IsFieldFree()) {
        return;
    }
    s_IsDone = true;
    const char* const wish = getenv("PCE_ROOM");
    if (wish == nullptr) {
        return;
    }
    if (strncmp(wish, "host", 4) == 0) {
        SetEachInOwnGame(getenv("PCE_ROOM_OWN") != nullptr);
        HostRoom(wish[4] == ':' ? wish + 5 : "");
        fprintf(stderr, "[online] the room's code is %s\n", s_Room.getCode().c_str());
    } else {
        JoinRoom(wish);
    }
}

void Update() {
    s_Room.m_Take = Take;
    Services::Update();
    StartFromEnvironment();
    const std::vector<Room::Message> deferred = std::move(s_Deferred);
    s_Deferred.clear();
    for (const Room::Message& message : deferred) {
        Take(message);
    }
    s_Room.finishFrame();  // what the frame before had to say
    // The app is in front again: the game stood still, or was never held at all.
    static double s_FrameAt = 0.0;
    const double now = GetTime();
    if (s_Room.isAway() && (now - s_FrameAt > 1.0 || now - s_AwayAt > 2.0)) {
        s_Room.setAway(false);
    }
    s_FrameAt = now;
    s_Room.update();
    if (const std::string why = s_Room.takeTurnedAway(); !why.empty()) {
        tools::Notify(features::ToWide(portOnlineNoteTr(why.c_str(), 0)));  // (the guest reads it as well)
    }
    TellChanges();
}
tools::Task s_Task(Update);

/** Left properly when the program ends, so that the others need not wait, and nothing is there to come back to. */
struct Leaver {
    ~Leaver() {
        if (s_Room.getPhase() != Room::PHASE_NONE) {
            s_Room.leave();
            ssResumeDelete();
        }
    }
} s_Leaver;

}  // namespace

Room& GetRoom() { return s_Room; }
bool IsTogether() { return s_Room.isInRoom() && s_Room.getPlayerCount() > 1; }
void Listen(uint8_t type, void (*take)(const Room::Message&)) { GetListeners()[type].push_back(take); }
void StepAway() {
    if (s_Room.isInRoom()) {
        s_AwayAt = GetTime();
        s_Room.setAway(true);
        s_Room.finishFrame();
    }
}

void PumpRoom(uint8_t type) {
    s_PumpedType = type;
    s_Room.finishFrame();
    s_Room.update();
    s_PumpedType = -1;
}
bool IsPublicRoom() { return portDirectStrangers() != 0; }
bool IsDirect(int seat) { return ssNetDirect(seat + 1) != 0; }

std::string GetServices() {
    const std::string own = portOnlineServices();
    const char* const relay = portOnlineRelay();
    return own.empty() ? GetServiceAddress(relay != nullptr ? relay : "") : own;
}

namespace {
std::string s_Listing;
bool s_HasListing = false;
}  // namespace

void ListNextRoom(const char* name) {
    s_HasListing = name != nullptr;
    s_Listing = name != nullptr ? name : "";
}

void HostRoom(const std::string& code) {
    s_Deferred.clear();
    // A room under a code that is known already is for the friends who have it, never for the list.
    portStateSyncListAs(s_HasListing ? s_Listing.c_str() : code.empty() && portOnlineMenuListMine() != 0 ? portOnlineMenuName() : nullptr);
    s_HasListing = false;
    s_Room.host(GetSettings(), ReadCode(code));
}

void HostAtPort(int port) {
    s_Deferred.clear();
    s_HasListing = false;
    portStateSyncListAs(nullptr);
    s_Room.hostAt(GetSettings(), port);
}

bool JoinAddress(const std::string& address) {
    if (address.empty() || address.size() > 100 || address.find_first_of(" \t\r\n") != std::string::npos) {
        return false;
    }
    s_Deferred.clear();
    s_Room.joinAt(GetSettings(), address);
    return true;
}

bool JoinRoom(const std::string& text) {
    const std::string code = ReadCode(text);
    if (code.empty()) {
        return false;
    }
    s_Deferred.clear();
    s_Room.join(GetSettings(), code);
    return true;
}

std::string GetOwnName() { return CleanName(portOnlineMenuName()); }

bool IsStreaming() { return portStreamerMode() != 0; }

std::u16string GetShownName(const std::string& name, int seat) {
    return IsStreaming() || name.empty() ? hud::GetText("ONLINE_PLAYER", {hud::ToText(seat + 1)})
                                         : features::ToWide(name);
}
std::u16string GetShownName(int seat) { return GetShownName(s_Room.getPlayer(seat).name, seat); }

std::u16string GetShownCode(const std::string& code) {
    char shown[32];
    portStreamerCode(code.c_str(), shown, sizeof(shown));
    return features::ToWide(shown);
}

std::string GetMemory(const std::string& key) {
    const auto it = GetMemories().find(key);
    return it != GetMemories().end() ? it->second : "";
}

void SetMemory(const std::string& key, const std::string& value) {
    GetMemories()[key] = value;
    std::vector<std::string> lines;
    for (const auto& one : GetMemories()) {
        lines.push_back(one.first + "=" + one.second);
    }
    tools::WriteLines(MEMORY_FILE, lines);
}

u32 GetSeatColor(int seat) { return portPlayerColour(seat >= 0 && seat < MAX_PLAYERS ? seat : 0); }

std::string GetMapName() {
    if (!tools::IsInGame() || wld::fld::g_Manager->m_GmapManager == nullptr || !wld::fld::g_Manager->m_MapLoaded) {
        return "";
    }
    const auto* map = wld::fld::g_Manager->m_GmapManager->getGmap();
    return map != nullptr ? std::string(map->m_Name) : "";
}

}  // namespace online
}  // namespace pce
