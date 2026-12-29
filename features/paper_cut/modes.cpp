// Leaving a mode (port/mode_leave.h) in this game: "Leave ..." on Paper Cut's pages, and Start twice in one of its battles.
// Which modes there are and how one is asked to end is Paper Cut's own code; here is what it asks of the game
// (port/mode_leave_game.h).
#include <stdio.h>

#include "encore/tools.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "pce/mouse.h"
#include "port/launcher_back.h"
#include "port/mode_leave.h"
#include "port/mode_leave_game.h"
#include "port/ui_kit_draw.h"
#include "pouch/pouch.h"
#include "tool_kit/pad.h"

namespace {

using namespace pce;

bool s_IsStart = false;  // in this frame
bool s_IsClick = false;  // the left button, too
int s_RightClicks = 0;   // since the start, without those on Paper Cut's page

features::EachFrame s_Frame([] {
    static bool s_IsInited = false;
    static tools::Press s_Press;
    if (!s_IsInited) {
        s_IsInited = true;
        portModeLeaveInit();
    }
    s_IsStart = s_Press.update((tools::ReadPlayersPad().hold & (hid::PAD_PLUS | hid::PAD_START)) != 0) && portKitSettingsUp() == 0;
    static int s_Clicks = 0;
    const int clicks = input::CountClicks(input::Mouse_Left);
    s_IsClick = clicks != s_Clicks && portKitSettingsUp() == 0;
    s_Clicks = clicks;
    static int s_Rights = 0;
    const int rights = input::CountClicks(input::Mouse_Right);
    s_RightClicks += portKitSettingsUp() == 0 ? rights - s_Rights : 0;
    s_Rights = rights;
    portModeSwitchFrame();
});

}  // namespace

extern "C" {

int portModeLeaveGameInBattle(void) { return hud::IsInBattle() ? 1 : 0; }

int portModeLeaveGameReady(void) {
    // (Mario waits between a run's battles, so it isn't asked whether he can walk)
    return portKitSettingsUp() == 0 && (hud::IsInBattle() || features::IsModeOn() || features::IsFieldFree()) ? 1 : 0;
}

int portModeLeaveGameFree(void) { return features::IsFieldFree() && !features::IsModeOn() ? 1 : 0; }

// (a mode's own stop ends its battle: battle_kit's StopBattle, at the end of the action that is on)
int portModeLeaveGameEscape(void) { return 1; }

int portModeLeaveGameStart(void) { return s_IsStart ? 1 : 0; }

// (the right button is the menus' B as well, and stays it)
int portModeLeaveGameRightClicks(void) { return s_RightClicks; }
int portModeLeaveGameClick(float* x, float* y) {
    const float HALF_WIDTH = 304.0f * 4.0f / 3.0f, HALF_HEIGHT = 240.0f;  // half the picture in the kit's units
    if (!s_IsClick) {
        return 0;
    }
    input::CountClicks(input::Mouse_Left, x, y);
    *x *= HALF_WIDTH;
    *y *= HALF_HEIGHT;
    return 1;
}

void portModeLeaveGameWhere(char* out, int size) {
    snprintf(out, static_cast<size_t>(size), "map %s%s", pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : "-",
             features::IsFieldFree() ? ", Mario free" : "");
}

}  // extern "C"
