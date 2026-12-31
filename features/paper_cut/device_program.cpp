// What Paper Cut's code asks of the running game as a program: its clock, day and room, the fight's menu, the sticks put
// right, and what this program doesn't have (a safe start, the disc's addresses, its own menu pages).
#include <dolphin/pad.h>
#include <imgui.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <string>

#include "encore/features.h"
#include "encore/steady.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "launcher.h"
#include "online/net/room.h"
#include "online/online.h"
#include "pce/controls.h"
#include "pce/input.h"
#include "mods/patches.h"
#include "port/boot_fail.h"
#include "port/eu_text.h"
#include "port/flight.h"
#include "port/labs.h"
#include "port/mod_host.h"
#include "port/mods.h"
#include "port/overlay_place.h"
#include "port/pause_forms.h"
#include "port/statesync.h"
#include "port/stick_cal.h"
#include "port/toggles.h"
#include "port/whats_new.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "shared/shared.h"
#include "travel/travel.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/work.h"
#include "wld/fld/player/player.h"

extern "C" {
#include "port/platform.h"
#include "port/story_test.h"
}

namespace {

// How far down the status bar comes, of the picture's 720 (as the UI kit's boxes keep clear of it).
const float STATUS_BAR = 150.0f / 720.0f;

// ---------------------------------------------------------------------------------------------------------------------
// The sticks put right: the host does it, with 16 of Paper Cut's 32 directions, for the controller in use
// ---------------------------------------------------------------------------------------------------------------------

const int STEP = PORT_STICKCAL_SECTORS / pce::input::StickRange::DIRECTIONS;
const float HOST = pce::input::STICK_MAX / 127.0f;
// As stick_cal_pc.c: a full push has to reach the end, so the end is a little nearer than was measured.
const float HEADROOM = 0.97f;

void ReadSticks() {
    int32_t raw[4];
    pce::input::GetRawSticks(&raw);
    const auto toPad = [](int32_t value) { return static_cast<s8>(std::clamp<int32_t>(static_cast<int32_t>(lroundf(value / HOST)), -127, 127)); };
    PADStatus pads[PAD_MAX_CONTROLLERS] = {};
    for (int i = 1; i < PAD_MAX_CONTROLLERS; i++) {
        pads[i].err = PAD_ERR_NO_CONTROLLER;
    }
    pads[0].stickX = toPad(raw[0]);
    pads[0].stickY = toPad(raw[1]);
    pads[0].substickX = toPad(raw[2]);
    pads[0].substickY = toPad(raw[3]);
    portStickCalPad(pads);  // (keeps the raw stick for the page that measures it)
}

/** The host's settings are written anew in each frame, before this, by whoever has the keys and buttons. */
void CorrectSticks() {
    const PortStickCal* cal = portLabOn("stick_cal") ? portStickCalFind(portStickCalPortGuid(0)) : nullptr;
    if (cal == nullptr || !cal->on) {
        return;
    }
    pce::input::Controls controls = pce::input::GetControls();
    for (int i = 0; i < 2; i++) {
        const PortStickCalStick& from = cal->stick[i];
        pce::input::StickRange& to = controls.sticks[i];
        to = pce::input::StickRange();
        to.isOn = true;
        to.centreX = static_cast<int16_t>(from.cx * HOST);
        to.centreY = static_cast<int16_t>(from.cy * HOST);
        float sum = 0.0f;
        for (int k = 0; k < pce::input::StickRange::DIRECTIONS; k++) {
            const int reach = from.reach[k * STEP] != 0 ? from.reach[k * STEP] : 127;
            const float host = reach * HOST * HEADROOM * static_cast<float>(cal->outer) / 100.0f;
            to.reach[k] = static_cast<int16_t>(std::clamp(host, 1.0f, 32767.0f));
            sum += reach * HOST;
        }
        // The host has one dead zone for all directions: Paper Cut's share of the mean reach.
        to.inner = static_cast<int16_t>(sum / pce::input::StickRange::DIRECTIONS * static_cast<float>(cal->inner) / 100.0f);
    }
    pce::input::SetControls(controls);
}

pce::shared::EachFrame s_Frame([] {
    ReadSticks();
    CorrectSticks();
});

}  // namespace

extern "C" {

// The disc's addresses of the GameCube's low memory; nothing here reads it as such.
u32 portGcLowMem[0x5000 / 4];

// Missing: the names in the GameCube game's program (its variables file by file), for the randomizer's and mods' tools.
extern const char* const portStaticsIndex[];
const char* const portStaticsIndex[] = {nullptr};

/** An error Paper Cut's code can't go on from. */
void OSPanic(const char* file, int line, const char* format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(stderr, "[paper_cut] %s:%d: ", file, line);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    fflush(stderr);
    va_end(args);
    abort();
}

unsigned portLockstepDay(void) { return static_cast<unsigned>(pce_GetTime() / (24 * 60 * 60)); }

// This game's clocks count its own frames, which stop with it: nothing has to be held.
void portClockPause(void) {}
void portClockResume(void) {}

// The game always runs at 60 frames a second, and each is drawn.
int portFieldRate(void) { return 60; }
int portDrawFrames(void) { return 1; }

// Only Paper Cut's tests begin in a room of their own.
int portWarpSettled(void) { return 1; }

const char* portModGameMap(void) {
    static std::string s_Room;
    s_Room = pce::hud::IsInGame() ? pce::travel::GetRoom() : std::string();
    return s_Room.c_str();
}

int portStateSyncPlayersLinked(void) {
    const pce::online::Room& room = pce::online::GetRoom();
    int players = 0;
    for (int i = 0; room.isInRoom() && i < pce::online::MAX_PLAYERS; i++) {
        players += room.getPlayer(i).isHere ? 1 : 0;
    }
    return std::max(players, 1);
}

float portHudStatusRowsBottomOpen(void) { return pce::hud::IsInGame() || pce::hud::IsInBattle() ? STATUS_BAR : 0.0f; }

/** Where the hint of an action command stands, in the middle below the stage: left, bottom, right, top. 0: there is none now. */
int portAcHelpRect(float out[4]) {
    if (!pce::hud::IsInBattle() || wld::btl::g_ACHelpDisp.m_State == wld::btl::ACHELP_STATE_HIDDEN) {
        return 0;
    }
    out[0] = -230.0f, out[1] = -234.0f, out[2] = 230.0f, out[3] = -146.0f;
    return 1;
}

int portBattleCommandMenuUp(void) {
    using namespace wld::btl;
    if (g_BattleWork == nullptr || g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN ||
        g_BattleWork->m_SeqMove != BTLSEQ_MOVE_ACT || BattleGetSeq(g_BattleWork, SEQ_ACT) != BTLSEQ_ACT_COMMAND_INPUT) {
        return -1;
    }
    const unit::BTLUNIT* acting = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    return acting != nullptr && acting->m_Belong == unit::BTL_BELONG_PLAYER ? acting->m_KindId != UNITKIND_MARIO : -1;
}

int portStickCalMarioMotion(void) {
    using namespace wld::fld::player;
    const Player* mario = pce::hud::IsInGame() ? pce::features::GetPlayer() : nullptr;
    if (mario == nullptr) {
        return -2;
    }
    const s32 state = mario->getStateId();
    return state == STATE_STAY ? 0 : state == STATE_WALK ? 1 : state == STATE_RUN ? 2 : -1;
}

// (what watches over a start until the first pictures: failed_start.cpp)
void portCrashBootDone(void) {}
int portCrashBooting(void) { return 0; }
int portCrashBootStage(int) { return 0; }
void portFreezeWatchHold(int) {}
// (why the program is about to end, for the log that a report takes along)
void portCrashSetMessage(const char* text) {
    if (text[0] != '\0') {
        fprintf(stderr, "[crash] %s\n", text);
    }
}

// Missing: the European GameCube disc's corrected lines. This game has its own text.
int portEuTextLinked(void) { return 0; }

// Missing: the "Your games" page this points to; without it the pointer would open nothing, so nothing is drawn.
void portYourGamesPointer(const char*) {}

// Paper Cut's room online is told that the device goes to sleep. This game's rooms notice a lost line by themselves
// (features/online). Weak: the iPhone's own answer is in port/ios.
__attribute__((weak)) void portStateSyncBackground(int) {}

// The remake's files are this game's own: their folder is never gone.
const char* portRemakeFolderGoneText(void) { return ""; }

}  // extern "C"

// The GameCube program's variables are looked at by their names. This game's data has the names that a mod's patches use, and
// what is seen is the table that is loaded now ("?" begins the answer for a name unknown).
std::string portModsPeek(const std::string& target) {
    const std::string value = pce::mods::PeekPatch(target);
    return !value.empty() ? value : "? No such place in the tables that are loaded now. For example: items[ITEM_USE_KINOKO].price";
}
