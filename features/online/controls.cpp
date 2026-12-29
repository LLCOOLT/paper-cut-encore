#include "coop/coop.h"
#include "hud/keys.h"
#include "online.h"
#include "port/bindings.h"
#include "port/notes.h"
#include "port/ping.h"
#include "tool_kit/tools.h"

namespace pce {
namespace online {
namespace {

Controls s_Controls = {};
uint32_t s_Before = ~0u;
bool s_IsRead = false;               // in this frame
int s_KeepsStick = 0, s_KeepsA = 0, s_KeepsL = 0, s_KeepsWheel = 0;  // frames still to go

bool IsWanted() { return ((IsTogether() || coop::GetPlayerCount() > 1) && portPingsOn() != 0) || portNotesOn() != 0; }

keys::Filter s_Filter(IsWanted, [](input::PlayerState& pad) {
    // The notes' and the pings' buttons are the ones that the player has bound. With Minus held the left stick's click is
    // the way to a clip.
    uint32_t buttons = pad.buttons & ~(input::Button_StickL | input::Button_StickR);
    if (portBindingsHeld(PORT_BIND_NOTE_READ) != 0 && (pad.buttons & input::Button_Minus) == 0) {
        buttons |= input::Button_StickL;
    }
    if (s_KeepsL > 0) {
        // Beside a note the game's L reads it: a controller has no button left that the game doesn't use.
        s_KeepsL--;
        buttons |= (pad.buttons & input::Button_L) != 0 ? input::Button_StickL : 0u;
        pad.buttons &= ~input::Button_L;
    }
    if ((pad.buttons & input::Button_StickR) != 0 || portBindingsHeld(PORT_BIND_PING) != 0) {
        buttons |= input::Button_StickR;
    }
    const uint32_t pressed = buttons & ~s_Before, released = s_Before & ~buttons;
    s_Controls.isPingHeld = (buttons & input::Button_StickR) != 0;
    s_Controls.isPingPressed = (pressed & input::Button_StickR) != 0;
    s_Controls.isPingReleased = (released & input::Button_StickR) != 0;
    s_Controls.isNoteHeld = (buttons & input::Button_StickL) != 0;
    s_Controls.isNotePressed = (pressed & input::Button_StickL) != 0;
    s_Controls.isAPressed = (pressed & input::Button_A) != 0;
    s_Controls.isBPressed = (pressed & input::Button_B) != 0;
    s_Controls.leftX = static_cast<f32>(pad.leftX) / input::STICK_MAX;
    s_Controls.leftY = static_cast<f32>(pad.leftY) / input::STICK_MAX;
    s_Controls.rightX = static_cast<f32>(pad.rightX) / input::STICK_MAX;
    s_Controls.rightY = static_cast<f32>(pad.rightY) / input::STICK_MAX;
    s_Before = buttons;
    s_IsRead = true;
    if (s_KeepsStick > 0) {
        s_KeepsStick--;
        pad.rightX = pad.rightY = 0;
    }
    if (s_KeepsWheel > 0) {
        s_KeepsWheel--;
        pad.leftX = pad.leftY = 0;
        pad.buttons &= ~(input::Button_A | input::Button_B);
    }
    if (s_KeepsA > 0) {
        s_KeepsA--;
        pad.buttons &= ~input::Button_A;
    }
});

/** Runs last or first among the tasks, no matter: what was read stays for exactly one round of them. */
tools::Task s_Task([] {
    if (!s_IsRead) {
        s_Controls = Controls();
        if (!IsWanted()) {
            s_Before = ~0u;
        }
    }
    s_IsRead = false;
});

}  // namespace

const Controls& GetControls() { return s_Controls; }
// The game reads the pad once more before the tasks run again.
void KeepRightStick() { s_KeepsStick = 2; }
void KeepA() { s_KeepsA = 2; }
void KeepL() { s_KeepsL = 2; }
void KeepWheel() { s_KeepsWheel = 2; }

}  // namespace online
}  // namespace pce
