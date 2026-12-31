// What Paper Cut's own code asks about online play and replays (port/include/port/statesync.h, online_social.h,
// replay.h), answered with this game's room (features/online).
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <algorithm>
#include <string>

#include "encore/tools.h"
#include "framework/kit.h"
#include "online/net/room.h"
#include "online/online.h"
#include "port/boards.h"
#include "port/labs.h"
#include "port/playmodes.h"
#include "port/online_social.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "shared/shared.h"

namespace {

using pce::online::Room;

const char NOT_A_CODE[] = "That isn't a room code: 8 letters and numbers, like K7P2-QX9M.";

const char* (*s_GetOwnTitle)(void) = nullptr;                // (runs_playbill.cpp)
const char* (*s_GetTitleName)(const char* id) = nullptr;

std::string s_Refused;  // why nothing was started, until the next try

/** The player's place as this game counts it, from 1 to 4 there; -1 for none that is taken. */
int GetSeat(int player) {
    const Room& room = pce::online::GetRoom();
    return player >= 1 && player <= pce::online::MAX_PLAYERS && room.isInRoom() && room.getPlayer(player - 1).isHere ? player - 1 : -1;
}

// --- The room as it was when the program was closed without leaving it (online_resume_pc.c keeps the file) ---

enum Offer { OFFER_UNKNOWN, OFFER_THERE, OFFER_NONE };
Offer s_Offer = OFFER_UNKNOWN;
SsResumeFile s_Offered;
bool s_IsKept = false;  // this run's room is in the file

const double KEEP_SECONDS = 2.0;

/** While others are in the room it is kept every two seconds, so that the file's time says when this game went. */
void KeepRoom() {
    static double s_At = 0.0;
    const double now = pce::online::GetTime();
    if (!pce::online::IsTogether() || now - s_At < KEEP_SECONDS) {
        return;
    }
    s_At = now;
    SsResumeFile file;
    memset(&file, 0, sizeof(file));
    if (!ssNetResumeInfo(&file.net) || ssNetSelfDown()) {
        return;
    }
    file.player = file.seat = pce::online::GetRoom().getSeat() + 1;
    snprintf(file.hostName, sizeof(file.hostName), "%s", pce::online::GetRoom().getPlayer(0).name.c_str());
    file.succ = file.net.host != 0 && portLabOn("succession") != 0;
    ssResumeWrite(&file);
    s_IsKept = true;
}

void ForgetKept() {
    if (s_IsKept) {
        ssResumeDelete();
        s_IsKept = false;
    }
    s_Offer = OFFER_NONE;  // this run had a room of its own
}

pce::features::EachFrame s_Frame([] { KeepRoom(); });

}  // namespace

extern "C" {

int portStateSyncPhase(void) {
    switch (pce::online::GetRoom().getPhase()) {
        case Room::PHASE_NONE:
            return s_Refused.empty() ? PORT_SYNC_OFF : PORT_SYNC_FAILED;
        case Room::PHASE_FAILED:
            return PORT_SYNC_FAILED;
        case Room::PHASE_OPEN:
            return pce::online::IsTogether() ? PORT_SYNC_LINKED : PORT_SYNC_WAITING;
        default:
            return PORT_SYNC_WAITING;
    }
}

// A room that failed stays on until it is left.
int portStateSyncOn(void) { return pce::online::GetRoom().getPhase() != Room::PHASE_NONE; }

int portStateSyncLinked(void) { return portStateSyncPhase() == PORT_SYNC_LINKED; }

const char* portStateSyncNote(void) {
    if (!s_Refused.empty()) {
        return s_Refused.c_str();
    }
    const Room& room = pce::online::GetRoom();
    return room.getPhase() == Room::PHASE_FAILED ? room.getNote().c_str() : ssNetNote();
}

const char* portStateSyncCode(void) { return ssNetCode(); }

void portStateSyncLeave(void) {
    s_Refused.clear();
    if (portStateSyncOn()) {
        pce::online::GetRoom().leave();
        ForgetKept();
    }
}

void portStateSyncAppQuit(void) { portStateSyncLeave(); }

int portStateSyncRetry(void) {
    pce::online::GetRoom().retry();
    return portStateSyncOn() && portStateSyncPhase() != PORT_SYNC_FAILED;
}

int portStateSyncHost(int byAddress, int port) {
    if (portStateSyncOn()) {
        return 1;  // the room there is goes on
    }
    if (const char* const why = portStateSyncSoloOnly()) {
        s_Refused = why;
        return 0;
    }
    s_Refused.clear();
    if (byAddress) {
        pce::online::HostAtPort(port);
        return portStateSyncPhase() != PORT_SYNC_FAILED;
    }
    pce::online::HostRoom("");
    return portStateSyncPhase() != PORT_SYNC_FAILED;
}

int portStateSyncHostCode(const char* code) {
    if (portStateSyncOn()) {
        return 1;
    }
    if (const char* const why = portStateSyncSoloOnly()) {
        s_Refused = why;
        return 0;
    }
    if (code == nullptr || pce::online::ReadCode(code).empty()) {
        s_Refused = NOT_A_CODE;
        return 0;
    }
    s_Refused.clear();
    SsResumeFile file;
    if (ssResumeRead(&file) && file.net.host && file.net.room && pce::online::ReadCode(file.net.where) == pce::online::ReadCode(code)) {
        ssNetHostedSet(file.net.where, file.net.ticket, file.net.hostN);  // hosted as the game closed: still its room
    }
    pce::online::HostRoom(code);
    return portStateSyncPhase() != PORT_SYNC_FAILED;
}

int portStateSyncJoin(const char* text) {
    if (portStateSyncOn()) {
        return 1;
    }
    if (const char* const why = portStateSyncSoloOnly()) {
        s_Refused = why;
        return 0;
    }
    s_Refused.clear();
    // Anything with a dot or a colon is an address, which no code has.
    const bool isAddress = text != nullptr && strpbrk(text, ".:") != nullptr;
    if (text == nullptr || !(isAddress ? pce::online::JoinAddress(text) : pce::online::JoinRoom(text))) {
        s_Refused = NOT_A_CODE;
        return 0;
    }
    return portStateSyncPhase() != PORT_SYNC_FAILED;
}

int portStateSyncInviteCode(const char* url, char* out, size_t size) {
    // papercut-encore://join/CODE only, or papercut:// as 0.1.0 made them, whatever comes after a / ? or #.
    if (url == nullptr || out == nullptr || !portIsInviteLink(url)) {
        return 0;
    }
    const char* rest = strchr(url, ':') + 1;
    rest += strspn(rest, "/");
    if (strncasecmp(rest, "join/", 5) != 0) {
        return 0;
    }
    rest += 5;
    std::string code = pce::online::ReadCode(std::string(rest, strcspn(rest, "/?#")));
    code.erase(std::remove(code.begin(), code.end(), '-'), code.end());
    if (code.empty() || code.size() + 1 > size) {
        return 0;
    }
    memcpy(out, code.c_str(), code.size() + 1);
    return 1;
}

int portStateSyncInviteLink(char* out, size_t size) {
    const std::string code = pce::online::GetRoom().getCode();
    if (code.empty()) {
        return 0;
    }
    return snprintf(out, size, "%s://join/%s", gPortInviteScheme, code.c_str()) < static_cast<int>(size);
}

const char* portStateSyncPlayerName(int player) {
    static std::string s_Names[pce::online::MAX_PLAYERS];
    const int seat = GetSeat(player);
    if (seat < 0) {
        return "";
    }
    s_Names[seat] = pce::online::GetRoom().getPlayer(seat).name;
    return s_Names[seat].c_str();
}

void portStateSyncPlayerNameShown(int player, char* out, size_t size) {
    // "Player 2" while the player streams, but not for himself.
    const int seat = GetSeat(player);
    const bool isSelf = seat >= 0 && seat == pce::online::GetRoom().getSeat();
    snprintf(out, size, "%s", isSelf      ? portStateSyncPlayerName(player)
                              : seat >= 0 ? pce::shared::ToUtf8(pce::online::GetShownName(seat)).c_str()
                                          : "");
}

int portStateSyncRemove(int player) {
    Room& room = pce::online::GetRoom();
    const int seat = GetSeat(player);
    if (seat < 0 || !room.isHost() || seat == room.getSeat()) {
        return 0;
    }
    room.remove(seat);
    return 1;
}

// Each player keeps his own Mario and file here, so nobody plays on another one's.
int portStateSyncCoopGuest(void) { return 0; }

int portStateSyncPartyRole(void) { return !portStateSyncLinked() ? 0 : pce::online::GetRoom().isHost() ? 1 : 2; }

int portStateSyncFieldCalm(void) {
    return portStateSyncOn() && pce::features::IsFieldFree() && !pce::online::IsInOthersBattle();
}

int portStateSyncResumeOffer(char* hostName, size_t cap, int* hosted) {
    if (portStateSyncOn()) {
        return 0;
    }
    if (s_Offer == OFFER_UNKNOWN) {
        s_Offer = ssResumeRead(&s_Offered) ? OFFER_THERE : OFFER_NONE;
    }
    if (s_Offer != OFFER_THERE || !s_Offered.net.room || ssResumeNow() - s_Offered.at > ssResumeMaxS()) {
        return 0;
    }
    if (hostName != nullptr && cap > 0) {
        snprintf(hostName, cap, "%s", s_Offered.hostName);
    }
    if (hosted != nullptr) {
        *hosted = s_Offered.net.host;
    }
    return 1;
}

int portStateSyncResumeRoom(char* out, size_t size) {
    if (!portStateSyncResumeOffer(nullptr, 0, nullptr)) {
        if (size > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    snprintf(out, size, "%s", s_Offered.net.where);
    return 1;
}

void portStateSyncResumeForget(void) {
    ssResumeDelete();
    s_Offer = OFFER_NONE;
}

int portStateSyncResume(void) {
    if (!portStateSyncResumeOffer(nullptr, 0, nullptr)) {
        return 0;
    }
    const SsResumeFile file = s_Offered;
    s_Offer = OFFER_NONE;
    s_Refused.clear();
    // A host who was gone for long enough has a player going on with the room by now, and comes back as one.
    const long long SUCCESSOR_SECONDS = 10;
    const bool isHostAgain = file.net.host != 0 && (!file.succ || ssResumeNow() - file.at < SUCCESSOR_SECONDS);
    ssNetResumeSet(isHostAgain == (file.net.host != 0) ? file.net.nonce : 0, file.net.ticket, file.net.asPeer,
                   isHostAgain ? file.net.peers : nullptr);
    if (file.net.host && file.net.hostN != 0) {
        ssNetResumeHost(file.net.hostN, isHostAgain ? SS_HOST_OWN : SS_HOST_WAS);
    }
    if (isHostAgain) {
        pce::online::HostRoom(file.net.where);
    } else {
        pce::online::JoinRoom(file.net.where);
    }
    return portStateSyncPhase() != PORT_SYNC_FAILED;
}

const char* portStateSyncSoloOnly(void) {
    return portHardcoreActive()         ? "Hardcore files are single-player: they can't play online."
           : portBoardRunState() != 0 ? "Leaderboard runs are single-player: they can't play online."
                                       : nullptr;
}

const char* portStateSyncPlayerTitle(int player) {
    static std::string s_Titles[pce::online::MAX_PLAYERS];
    const int seat = GetSeat(player);
    if (seat < 0) {
        return "";
    }
    s_Titles[seat] = seat == pce::online::GetRoom().getSeat() ? portStateSyncTitleOwn() : pce::online::GetRoom().getPlayer(seat).title;
    return s_Titles[seat].c_str();
}

const char* portStateSyncPlayerTitleShown(int player) {
    const char* const id = portStateSyncPlayerTitle(player);
    const char* const name = id[0] != '\0' && s_GetTitleName != nullptr ? s_GetTitleName(id) : nullptr;
    return name != nullptr ? name : "";  // (one that this game doesn't know, a newer game's: none)
}

void portStateSyncTitleSource(const char* (*own)(void), const char* (*nameOf)(const char* id)) {
    s_GetOwnTitle = own;
    s_GetTitleName = nameOf;
}

// The title of the Playbill that this player wears: its id, as it goes to others.
const char* portStateSyncTitleOwn(void) {
    static char s_Title[SS_NAME];
    const char* const own = s_GetOwnTitle != nullptr ? s_GetOwnTitle() : "";
    const bool isId = strlen(own) < sizeof(s_Title) && std::all_of(own, own + strlen(own), [](unsigned char c) {
                          return isalnum(c) != 0 || c == '.' || c == '_' || c == '-';
                      });
    snprintf(s_Title, sizeof(s_Title), "%s", isId ? own : "");
    return s_Title;
}

// Missing: joining a room only to watch it (the battles alone can be watched, features/online/spectate.cpp).
void portStateSyncWatchNext(int) {}

}  // extern "C"
