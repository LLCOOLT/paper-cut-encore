// Player 1's controller goes away while the game is played (its battery is empty, somebody pulled the plug): the game holds, says so and
// goes on with whichever controller Plus is pressed on, or with Escape on the keyboard. The console's own page for that has no
// counterpart on a computer. (Paper Cut's second_player_pc.c, portCoopPadLost)
#include <stdio.h>

#include <chrono>
#include <thread>

#include "coop.h"
#include "encore/features.h"
#include "framework/package.h"
#include "encore/tools.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "nn/oe/oe_PerformanceApi.h"
#include "nn/os/os_Tick.h"
#include "pce/input.h"
#include "pce/pads.h"
#include "pce/window.h"
#include "port/tr.h"
#include "sys/time/manager.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"

extern "C" int portStateSyncOn(void);
void pce_NoteWait();  // features/paper_cut/flight.cpp

namespace pce {
namespace coop {
namespace {

const int KEY_ESCAPE = 0x1b;
const int GONE_FRAMES = 20;   // one that only blinks doesn't count
const int DRAWN_FRAMES = 3;   // the note is in the picture before the game holds

int s_Shown = 0;  // frames that the note has been up; 0: nothing is lost

bool HasPad() { return input::GetMainPadState().connected; }

bool IsPlus(int pad) { return input::GetPad(pad).connected && (input::GetPad(pad).buttons & input::Button_Plus) != 0; }

/** The number of the controller that Plus is down on, PAD_COUNT for player 1's own one, or -1. */
int FindPlus() {
    if (HasPad() && (input::GetMainPadState().buttons & input::Button_Plus) != 0) {
        return input::PAD_COUNT;
    }
    for (int pad = 0; pad < input::PAD_COUNT; pad++) {
        if (IsPlus(pad)) {
            return pad;
        }
    }
    return -1;
}

void Hold() {
    static bool s_HadPad = false;
    static int s_GoneFrames = 0;
    if (s_Shown == 0) {
        const bool isLost = s_HadPad && !HasPad();
        s_GoneFrames = isLost ? s_GoneFrames + 1 : 0;
        if (!isLost) {
            s_HadPad = HasPad() && features::IsInGame();
            return;
        }
        s_HadPad = features::IsInGame() && portStateSyncOn() == 0;
        if (!s_HadPad || s_GoneFrames < GONE_FRAMES) {
            return;
        }
        fprintf(stderr, "[coop] player 1's controller went away: the game holds until a Plus\n");
    }
    if (++s_Shown <= DRAWN_FRAMES) {
        return;
    }
    tools::Press escape;
    int down = -1;
    bool isKey = false;
    while (!gfx::IsWindowClosing() && !isKey) {
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
        pce_NoteWait();  // (no picture comes, and that is no freeze)
        const int plus = FindPlus();
        if (plus < 0 && down >= 0) {
            break;  // (let go again: nobody else may take it for a press)
        }
        down = plus >= 0 ? plus : down;
        isKey = escape.update(tools::IsKeyDown(KEY_ESCAPE));
    }
    if (down >= 0 && down < input::PAD_COUNT && down != input::GetMainPad()) {
        // Another one than the host reads for player 1; whoever played on it has their place kept.
        for (int player = 1; player < PLAYER_COUNT; player++) {
            if (GetPlayerController(player) == down) {
                Leave(player);
            }
        }
        input::SetStandIn(down == input::GetHostPad() ? -1 : down);
    }
    fprintf(stderr, "[coop] player 1 goes on with %s\n", isKey ? "the keyboard" : down == input::PAD_COUNT ? "their controller" : "another controller");
    s_Shown = 0;
    s_GoneFrames = 0;
    s_HadPad = false;
    // The time that passed is no time of the game.
    sys::time::g_TimeManager->m_LastTick = nn::os::ConvertToTick(nn::oe::GetProgramTotalActiveTime()).m_Value;
}
tools::Task s_Hold(Hold);

hud::Painter s_Note([](hud::Canvas& canvas) {
    if (s_Shown == 0) {
        return;
    }
    char title[128];
    snprintf(title, sizeof(title), portTrGame("%s's controller disconnected"), "1P");
    canvas.polygon({{0.0f, 0.0f}, {hud::WIDTH, 0.0f}, {hud::WIDTH, hud::HEIGHT}, {0.0f, hud::HEIGHT}}, 0x00000090u);
    canvas.window(520.0f, 430.0f, 880.0f, 190.0f, hud::WHITE);
    hud::TextStyle style;
    style.align = hud::ALIGN_CENTER;
    style.size = 44.0f;
    style.color = GetPlayerColor(0);
    canvas.text(960.0f, 458.0f, features::ToWide(title), style);
    style.size = 38.0f;
    style.color = 0x3c3c3cffu;
    std::u16string text = features::ToWide(portTr("Press {START} on a controller to continue."));
    // (portTr puts a letter of the settings' own font for the button, which this layer doesn't have)
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] >= 0xe000 && text[i] < 0xf900) {
            text.replace(i, 1, u"{START}");
        }
    }
    canvas.text(960.0f, 536.0f, text, style);
});

}  // namespace
}  // namespace coop
}  // namespace pce
