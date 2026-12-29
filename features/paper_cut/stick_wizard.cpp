// Paper Cut's stick calibration measured on the spot (port/stick_cal.h, pause_stickcal_aurora.c): it draws its page with the
// GameCube game's windows. Here the same steps stand in this game's window over whatever menu asked for them, and that menu
// gets no buttons meanwhile.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "encore/features.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "hud/keys.h"

extern "C" {
#include "port/pause_forms.h"
#include "port/stick_cal.h"
const char* portTrGame(const char* text);
}

namespace {

using namespace pce::hud;

const f32 LEFT = 460.0f, TOP = 270.0f, WINDOW_WIDTH = 1000.0f, WINDOW_HEIGHT = 520.0f;
const f32 DIAL = 120.0f;                // the radius of the picture of a stick
const f32 STICK_RANGE = 127.0f;         // how far a raw stick can reach
const int DONE_TURNS = 200;

const int WORD_FRAMES = 60;

u32 s_LastButtons = 0;
std::u16string s_Word;  // said for a moment over the menu, which hides Paper Cut's notices
int s_WordFrames = 0;

bool IsUp() { return portStickCalWizardStep() != PORT_STICKCAL_STEP_NONE; }

std::u16string Say(const char* text) {
    std::string said = portTrGame(text);
    const size_t at = said.find("C-stick");
    if (at != std::string::npos) {
        said.replace(at, strlen("C-stick"), "right stick");
    }
    return pce::features::ToWide(said);
}

void Tell(const char* text) {
    s_Word = Say(text);
    s_WordFrames = WORD_FRAMES;
}

const char* GetStepText(int step) {
    switch (step) {
    case PORT_STICKCAL_STEP_REST:
        return "Let go of both sticks and wait a moment.";
    case PORT_STICKCAL_STEP_ROLL:
        return "Push the stick all the way and roll it around the edge twice. {B} cancels.";
    case PORT_STICKCAL_STEP_ROLL_C:
        return "Now the C-stick: all the way, around the edge twice. {A} skips it.";
    default:
        return "Try the stick: {A} saves, {B} cancels.";
    }
}

void Open(int) {
    // (0 names the controller that a pad without one would have, too)
    if (portStickCalPortGuid(0) == nullptr || portStickCalPortGuid(0)[0] == '\0') {
        Tell("No controller");
        return;
    }
    s_LastButtons = ~0u;  // the press that opened it is no answer
    portStickCalWizardBegin(0);
}

bool s_IsEnding = false;  // the button that ended it is still down: the menu under it must not take it, too

pce::keys::Filter s_Filter([] { return IsUp() || s_IsEnding; }, [](pce::input::PlayerState& pad) {
    if (!IsUp()) {
        s_LastButtons &= pad.buttons;
        s_IsEnding = s_LastButtons != 0;
        pad.buttons &= ~s_LastButtons;
        return;
    }
    const u32 pressed = pad.buttons & ~s_LastButtons;
    s_LastButtons = pad.buttons;
    const int step = portStickCalWizardStep();
    if ((pressed & pce::input::Button_B) != 0) {
        portStickCalWizardCancel();
    } else if ((pressed & pce::input::Button_A) != 0 && step == PORT_STICKCAL_STEP_ROLL_C) {
        portStickCalWizardSkip();
    } else if ((pressed & pce::input::Button_A) != 0 && step == PORT_STICKCAL_STEP_REVIEW) {
        Tell(portStickCalWizardSave() ? "Saved" : "Couldn't save");
    }
    s_IsEnding = !IsUp();
    pad.buttons = 0;
    pad.leftX = pad.leftY = pad.rightX = pad.rightY = 0;
});

Updater s_Updater([] {
    s_WordFrames = std::max(s_WordFrames - 1, 0);
    if (IsUp()) {
        portStickCalWizardFrame();
    }
});

void PaintStick(Canvas& canvas, f32 x, f32 y, int stick) {
    int rawX = 0, rawY = 0;
    portStickCalRaw(0, stick, &rawX, &rawY);
    canvas.box(x - DIAL, y - DIAL, 2.0f * DIAL, 2.0f * DIAL, DIAL, 0xffffffff, INK, 4.0f);
    canvas.line({x - DIAL, y}, {x + DIAL, y}, 1.5f, 0x2a223060);
    canvas.line({x, y - DIAL}, {x, y + DIAL}, 1.5f, 0x2a223060);
    const f32 size = 16.0f;
    const f32 atX = x + static_cast<f32>(rawX) / STICK_RANGE * DIAL, atY = y - static_cast<f32>(rawY) / STICK_RANGE * DIAL;
    canvas.box(atX - size, atY - size, 2.0f * size, 2.0f * size, size, RED, INK, 3.0f);
}

Painter s_Painter([](Canvas& canvas) {
    if (s_WordFrames > 0) {
        canvas.plate(WIDTH * 0.5f, HEIGHT * 0.45f, s_Word, {.size = 36.0f, .color = INK, .align = ALIGN_CENTER}, PAPER);
    }
    if (!IsUp()) {
        return;
    }
    const int step = portStickCalWizardStep();
    const f32 middle = LEFT + WINDOW_WIDTH * 0.5f;
    canvas.window(LEFT, TOP, WINDOW_WIDTH, WINDOW_HEIGHT);
    canvas.text(middle, TOP + 34.0f, Say("Stick calibration"), {.size = 40.0f, .color = INK, .align = ALIGN_CENTER});
    canvas.text(middle, TOP + 94.0f, Say(GetStepText(step)),
                {.size = 30.0f, .color = INK, .align = ALIGN_CENTER, .maxWidth = WINDOW_WIDTH - 120.0f});
    canvas.setPlain(true);
    PaintStick(canvas, middle - 200.0f, TOP + 310.0f, 0);
    PaintStick(canvas, middle + 200.0f, TOP + 310.0f, 1);
    if (step == PORT_STICKCAL_STEP_ROLL || step == PORT_STICKCAL_STEP_ROLL_C) {
        const f32 width = 600.0f, height = 24.0f, top = TOP + WINDOW_HEIGHT - 66.0f;
        const f32 share = std::clamp(static_cast<f32>(portStickCalWizardTurns()) / static_cast<f32>(DONE_TURNS), 0.0f, 1.0f);
        canvas.gauge(middle - width * 0.5f, top, width, height, share);
    }
    canvas.setPlain(false);
});

}  // namespace

extern "C" {
extern const PortPausePage gPortPauseStickCal;
const PortPausePage gPortPauseStickCal = {.open = Open};
}
