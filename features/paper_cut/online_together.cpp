// Playing together as Paper Cut's code sees it (port/player_menu.h, port/players.h, port/together.h, and the bits of
// port/statesync.h that are about places): who has a seat, which character is theirs, and the notices that tell of it.
// The players here are those of features/coop, counted from 0 there; a port of Paper Cut's is the same number.
#include <stdio.h>

#include <mutex>
#include <string>

#include "linked_members.h"
#include "coop/coop.h"
#include "encore/features.h"
#include "encore/online_battle.h"
#include "hud/hud.h"
#include "online/online.h"
#include "pce/pads.h"
#include "pm64_guests/pm64_guests.h"
#include "online_rows.h"
#include "port/brothers.h"
#include "port/player_menu.h"
#include "port/players.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/together.h"
#include "port/ui_kit.h"
#include "port/ui_kit_draw.h"
#include "port/view.h"
#include "pouch/pouch.h"
#if __has_include("coop/join.h")
#include "coop/join.h"
#define HAS_JOIN 1
#else
#define HAS_JOIN 0
#endif

// The number of the controller in a port of Paper Cut's (pce/pads.h counts them the same way), or -1: dolphin/pad.h, whose
// other names are the GameCube's.
extern "C" s32 PADGetIndexForPort(u32 port);

namespace {

namespace coop = pce::coop;

// The partners have the same numbers in both games.
static_assert(pouch::PARTY_CHRISTINE == 1 && pouch::PARTY_NOKOTARO == 2 && pouch::PARTY_BARREL == 3 && pouch::PARTY_YOSHI == 4 &&
                  pouch::PARTY_CLOUD == 5 && pouch::PARTY_VIVIAN == 6 && pouch::PARTY_CHUCHULINA == 7,
              "Goombella, Koops, Bobbery, Yoshi, Flurrie, Vivian and Ms. Mowz");
static_assert(coop::PLAYER_COUNT == PORT_PLAYERS_MAX, "a port is a player");

/** Whether `port` is one of the players 2 to 4. */
bool IsSeat(int port) { return port >= 1 && port < coop::PLAYER_COUNT; }

/** Player 2 is Luigi. */
bool IsLuigi(int port) { return port == 1 && portBrothersSetting() != 0; }

/** The partner that this player walks, 1 to 7, or 0: Mario's own is player 2's, unless each has one of their own. */
int GetPartner(int port) {
    if (!IsSeat(port) || !coop::IsPlaying(port) || !pce::hud::IsInGame()) {
        return 0;
    }
    if (port >= coop::GetFirstCompanionPlayer()) {
        return coop::GetCompanion(port);
    }
    const s32 partner = pouch::g_PouchData->followingParty;
    return partner > 0 && partner < pouch::PARTY_COUNT ? partner : 0;
}

// --- The notice (Paper Cut's second_player_pc.c) ---

const int NOTICE_FRAMES = 210;

struct Notice {
    std::string text;
    bool isShown = false;
    bool isBattle = false;  // also during a battle, at the top
    bool isMade = false;  // already the game's text, not an English one to be translated
    int age = 0;
};
std::mutex s_Mutex;  // (the room's news may come from another thread than the one that draws)
Notice s_Notice;

void Tell(const char* text, bool isMade, bool isBattle = false) {
    if (text == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Notice = Notice();
        s_Notice.text = text;
        s_Notice.isShown = *text != '\0';  // (an empty one takes the last away)
        s_Notice.isMade = isMade;
        s_Notice.isBattle = isBattle;
    }
    printf("[coop] %s\n", text);
    fflush(stdout);
}

/** For each of the kit's frames: the notice stays for its time, and waits while the menu is open. */
void PostNotice() {
    std::string text;
    bool isMade, isBattle;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (!s_Notice.isShown || portKitStartMenuUp() || portPhotoOn()) {
            return;
        }
        if (++s_Notice.age >= NOTICE_FRAMES) {
            s_Notice.isShown = false;
            return;
        }
        text = s_Notice.text;
        isMade = s_Notice.isMade;
        isBattle = s_Notice.isBattle;
    }
    if (!pce::hud::IsInBattle() || isBattle) {
        portUiPostNotice("coop", pce::hud::IsInBattle() ? PORT_UI_AT_TOP : PORT_UI_AT_BOTTOM, 0, isMade ? text.c_str() : portUiGameText(text.c_str()));
    }
}

const bool s_IsPosting = [] {
    portUiAddPoster(PostNotice);
    return true;
}();

const pce::paper_cut::Row s_SecondPlayer("second_player", 1);

}  // namespace

extern "C" {

// --- Seats ---

int portCoopPlayers(void) { return coop::GetPlayerCount(); }

int portCoopPlayerHere(int player) { return player == 0 || (IsSeat(player) && coop::IsPlaying(player)) ? 1 : 0; }

int portCoopLocalSeatOpen(int port) { return IsSeat(port) && (s_SecondPlayer != 0 || IsLuigi(port)) ? 1 : 0; }

int portCoopUnseated(int port) {
    if (!IsSeat(port) || portStateSyncOn() || portReplayActive() || !portCoopLocalSeatOpen(port)) {
        return 0;
    }
    const s32 pad = PADGetIndexForPort(static_cast<u32>(port));
    return pad >= 0 && pad < pce::input::PAD_COUNT && pce::input::GetPad(pad).connected && !coop::IsPlaying(port) ? 1 : 0;
}

void portCoopSeatChosen(int port) {
    if (!IsSeat(port)) {
        return;
    }
    if (!portStateSyncOn() && !portCoopLocalSeatOpen(port)) {
        printf("[coop] seat %d not given: co-op is off\n", port + 1);
        fflush(stdout);
        return;
    }
#if HAS_JOIN
    const s32 pad = PADGetIndexForPort(static_cast<u32>(port));
    if (pad >= 0 && pad < pce::input::PAD_COUNT) {
        coop::Join(port, pad);
        printf("[coop] seat %d given on purpose: its controller plays\n", port + 1);
        fflush(stdout);
    }
#else
    // Missing: giving a seat to a controller (coop::Join); its player presses Plus, which gives them the next free one.
    printf("[coop] seat %d not given: its controller joins by Plus\n", port + 1);
    fflush(stdout);
#endif
}

void portCoopSeatLetGo(int port) {
    if (IsSeat(port)) {
        coop::Leave(port);
    }
}

// While the page with the players is up (features/coop/players.cpp) A takes the next seat; elsewhere Plus does.
int gPortTogetherJoinOpen = 0;

// --- Characters ---

int portCoopCharacterOf(int port) { return IsLuigi(port) && coop::IsPlaying(port) ? -1 : GetPartner(port); }

int portCoopPm64Of(int port) {
    // (0 without a linked game; the look is the party's, whoever walks the partner)
    const int partner = IsLuigi(port) ? 0 : GetPartner(port);
    return partner != 0 ? pce::pm64_guests::GetPartnerOnHost(partner) : 0;
}

int portCoopPixlOf(int port) {
    // (as above)
    const int partner = IsLuigi(port) ? 0 : GetPartner(port);
    return partner != 0 ? linked::GetWornPixl(partner) : 0;
}

const char* portCoopInterludeNameOf(int port) { return coop::GetInterludeName(port); }

// --- Notices ---

void portCoopNotice(const char* english) { Tell(english, false); }

void portCoopNoticeBattle(const char* text, int made) { Tell(text, made != 0, true); }

void portCoopNoticeMade(const char* shown) { Tell(shown, true); }

// --- The room ---

int portStateSyncSeatPlayer(int seat) {
    // (player n sits on seat n)
    return portStateSyncLinked() && seat >= 1 && seat <= pce::online::MAX_PLAYERS && pce::online::GetRoom().getPlayer(seat - 1).isHere
               ? seat
               : 0;
}

int portStateSyncSharedBattle(void) {
    // A battle fought with others leaves the presents of mystery boxes to the game that has it: the same question.
    return pce_KeepsPresents() ? 1 : 0;
}

int portStateSyncPort(void) { return ssNetPort(); }

// Paper Cut's Lua mods don't run in this game, so no two players have different ones.
int portStateSyncLuaSame(void) { return 1; }

}  // extern "C"
