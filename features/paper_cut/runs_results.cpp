// Paper Cut's results screen (port/results.h) in this game: every mode's run ends on it. The screen and its records are
// Paper Cut's own code; here is what it asks of the game (port/results_game.h), its turn in each frame and its controls.
// ui_kit.cpp draws it with the kit's windows.
#include "runs_results.h"

#include <dolphin/pad.h>
#include <stdlib.h>

#include "controllers_item_wheel.h"
#include "encore/steady.h"
#include "encore/tools.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "paper_cut/settings_tab.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/results_game.h"
#include "port/ui_kit.h"
#include "port/ui_kit_draw.h"
#include "snd/battle.h"
#include "snd/manager.h"
#include "snd/snd.h"
#include "tool_kit/pad.h"
#include "wld/fld/player/player.h"

extern "C" {
int portModeHoldingBlack(void);
int portSettingsIsOpen(void);
}

namespace {

using namespace pce;

const char STOP_NAME[] = "paper_cut_results";
const float HALF_WIDTH = 304.0f * 4.0f / 3.0f;  // half the picture in the kit's units
const float HALF_HEIGHT = 240.0f;

bool s_IsHeld = false;    // Mario stands still under the screen
bool s_IsDrawn = false;   // it has something to show in this frame
int s_LetGoFrames = 0;    // what closed the screen isn't pressed in the game, too

// The pointer in this frame, in the kit's units.
int s_Point = 0;
float s_X = 0.0f, s_Y = 0.0f;

bool HasControls() { return portResultsUp() == 2; }

/** The game's pad is empty while the screen has the controls. */
tools::PadFilter s_Filter(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (HasControls()) {
        *pad = tools::Pad();
        s_LetGoFrames = 1;
    } else if (s_LetGoFrames > 0) {
        s_LetGoFrames = pad->hold != 0 && s_LetGoFrames < 120 ? s_LetGoFrames + 1 : 0;
        *pad = tools::Pad();
    }
});

void ReadPointer() {
    s_Point = 0;
    const input::Mouse mouse = input::TakeMouse();
    if (mouse.isOverPicture && (mouse.hasMoved || mouse.clicks[input::Mouse_Left] > 0)) {
        s_X = mouse.x * HALF_WIDTH;
        s_Y = mouse.y * HALF_HEIGHT;
        s_Point = mouse.clicks[input::Mouse_Left] > 0 ? 1 : 2;
    }
    input::TouchPointerEvent touch;
    while (input::TakeTouchPointer(&touch)) {
        if (touch.type == input::TouchPointerEvent::Down) {
            s_X = (touch.x * 2.0f - 1.0f) * HALF_WIDTH;
            s_Y = (1.0f - touch.y * 2.0f) * HALF_HEIGHT;
            s_Point = 1;
        }
    }
}

void ReadPad() {
    const struct {
        u32 from;
        u16 to;
    } BUTTONS[] = {
        {hid::PAD_A, PAD_BUTTON_A},         {hid::PAD_B, PAD_BUTTON_B},       {hid::PAD_X, PAD_BUTTON_X},
        {hid::PAD_Y, PAD_BUTTON_Y},         {hid::PAD_L, PAD_TRIGGER_L},      {hid::PAD_R, PAD_TRIGGER_R},
        {hid::PAD_ZL, PAD_TRIGGER_L},       {hid::PAD_ZR, PAD_TRIGGER_R},     {hid::PAD_PLUS, PAD_BUTTON_START},
        {hid::PAD_START, PAD_BUTTON_START}, {hid::PAD_LEFT, PAD_BUTTON_LEFT}, {hid::PAD_RIGHT, PAD_BUTTON_RIGHT},
        {hid::PAD_UP, PAD_BUTTON_UP},       {hid::PAD_DOWN, PAD_BUTTON_DOWN},
    };
    PADStatus pads[PAD_CHANMAX] = {};
    for (int port = 1; port < PAD_CHANMAX; port++) {
        pads[port].err = PAD_ERR_NO_CONTROLLER;
    }
    const tools::Pad pad = tools::ReadPlayersPad();
    for (const auto& button : BUTTONS) {
        pads[0].button |= (pad.hold & button.from) != 0 ? button.to : 0;
    }
    pads[0].stickX = static_cast<s8>(pad.sticks[0] * 72.0f);
    pads[0].stickY = static_cast<s8>(pad.sticks[1] * 72.0f);
    portResultsPad(pads);
}

}  // namespace

namespace pce {
namespace paper_cut {

bool RunResults() {
    s_IsDrawn = false;
    if (portResultsUp() == 0) {
        return false;
    }
    if (HasControls() && portSettingsIsOpen() == 0) {
        ReadPointer();
        ReadPad();
    }
    portResultsFrame();
    if (portResultsModesTake() != 0) {
        pce_OpenPaperCutSettings("Modes", nullptr);
    }
    return s_IsDrawn && portSettingsIsOpen() == 0;  // (under Paper Cut's page it would show through)
}

bool HasResultsUp() { return HasControls(); }

}  // namespace paper_cut
}  // namespace pce

extern "C" {

void portResultsGameQueue(void) { s_IsDrawn = true; }

int portResultsGameIdle(void) {
    return features::IsFieldFree() && !features::IsModeOn() && !features::IsPageOpen() && portModeHoldingBlack() == 0 &&
           portKitSettingsUp() == 0;
}

int portResultsGameGone(void) {
    if (portReplayPlaying() != 0 && !pce_IsSteady()) {
        return 1;  // a replay is left: the results of its run go with it
    }
    return features::IsInGame() || features::IsModeOn() ? 0 : 1;
}

int portResultsGameHold(int on) {
    wld::fld::player::Player* const mario = features::GetPlayer();
    if (mario == nullptr) {
        s_IsHeld = false;  // the stop went with him
        return 0;
    }
    if (on == 0) {
        if (s_IsHeld) {
            mario->m_StopWait->restart(mario, STOP_NAME, true);
        }
        s_IsHeld = false;
    } else if (!s_IsHeld && !hud::IsInBattle()) {
        // (no enemy touches him either)
        s_IsHeld = mario->m_StopWait->requestStop(mario, STOP_NAME, as::ContextHandle(), false, true, 800, false, true, false, true);
    }
    return s_IsHeld ? 1 : 0;
}

void portResultsGameJingle(int outcome) {
    if (snd::Manager::s_Instance == nullptr) {
        return;
    }
    if (outcome == PORT_RESULTS_WON) {
        if (snd::g_Battle != nullptr) {
            snd::Battle::PlayFanfare("BGM_BTL_Level_Up");
        }
    } else if (outcome == PORT_RESULTS_LOST) {
        snd::se::Play("", "SE_SYS_NG", snd::Fade(0.0f), 0.0f, 1.0f);
    }
}

void portResultsGamePageTurn(void) { portUiSfx(PORT_UI_SFX_MOVE); }

void portResultsGameIcon(float x, float y, int icon, float scale, unsigned char alpha) {
    // (these stand on their foot, as the GameCube game's icons do)
    portKitIcon(x, y + 16.0f * scale, icon, scale, alpha);
}

int portResultsGamePoint(float* x, float* y) {
    *x = s_X;
    *y = s_Y;
    return s_Point;
}

void portResultsGameKeyZone(float, float, float, float) {}  // the touch controls step aside while the screen is up
void portResultsGameMenuPads(void) {}                       // A and B are what they are here

void portResultsGameDemoRewards(void) { portResultsRewardMade(-1, portUiGameFormat("+%d coins", 120)); }
void portResultsGameDemoPays(void) {}

}  // extern "C"
