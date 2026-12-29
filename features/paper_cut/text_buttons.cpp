// The buttons in Paper Cut's texts ({A}, {STICK}, {START}): its own code finds and draws them (extern/paper_cut:
// button_markup.cpp, button_glyphs.cpp), and asks here which button or key does what, and in whose look.
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>

#include <iterator>

#include "bind_actions.h"
#include "bindings/bindings.h"
#include "button_glyphs.h"
#include "comfort_prompts.h"
#include "pce/controls.h"
#include "pce/input.h"
#include "pce/pads.h"
#include "port/bindings.h"
#include "port/button_markup.h"

namespace {

using namespace pce;

/** Paper Cut's rows (port/bindings.h: A B X Y Z L R Start, then the directions) as this game's controls. Z is ZL. */
const int CONTROLS[] = {
    0, 1, 2, 3, 8, 6, 7, 10, 13, 15, 12, 14,
    input::Control_StickUp, input::Control_StickDown, input::Control_StickLeft, input::Control_StickRight,
    input::Control_RightStickUp, input::Control_RightStickDown, input::Control_RightStickLeft, input::Control_RightStickRight,
    9, 11,  // ZR and minus
};

/** A controller's button by its place in input::Button. The two triggers are axes, both sticks pressed in are buttons. */
const struct {
    int button;
    GlyphFace face;
} PAD_BUTTONS[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, GlyphFace::South}, {SDL_GAMEPAD_BUTTON_EAST, GlyphFace::East},
    {SDL_GAMEPAD_BUTTON_WEST, GlyphFace::West}, {SDL_GAMEPAD_BUTTON_NORTH, GlyphFace::North},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, GlyphFace::Other}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK, GlyphFace::Other},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, GlyphFace::LeftShoulder}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, GlyphFace::RightShoulder},
    {-1, GlyphFace::LeftTrigger}, {-1, GlyphFace::RightTrigger},
    {SDL_GAMEPAD_BUTTON_START, GlyphFace::Start}, {SDL_GAMEPAD_BUTTON_BACK, GlyphFace::Back},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, GlyphFace::Other}, {SDL_GAMEPAD_BUTTON_DPAD_UP, GlyphFace::Other},
    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, GlyphFace::Other}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, GlyphFace::Other},
};

/** The game's own pictures show the console's buttons, where they are on it: A is on the right. */
const GlyphFace CONSOLE_FACES[] = {GlyphFace::East, GlyphFace::South, GlyphFace::North, GlyphFace::West,
                                   GlyphFace::LeftTrigger, GlyphFace::LeftShoulder, GlyphFace::RightShoulder, GlyphFace::Start};

/** A key by Windows' number, as the options have it, for SDL. */
int GetScancode(int key) {
    static const struct {
        int key, scancode;
    } KEYS[] = {
        {0x26, SDL_SCANCODE_UP}, {0x28, SDL_SCANCODE_DOWN}, {0x25, SDL_SCANCODE_LEFT}, {0x27, SDL_SCANCODE_RIGHT},
        {0x0d, SDL_SCANCODE_RETURN}, {0x20, SDL_SCANCODE_SPACE}, {0x08, SDL_SCANCODE_BACKSPACE}, {0x09, SDL_SCANCODE_TAB},
        {0x1b, SDL_SCANCODE_ESCAPE}, {0xa0, SDL_SCANCODE_LSHIFT}, {0xa1, SDL_SCANCODE_RSHIFT}, {0xa2, SDL_SCANCODE_LCTRL},
        {0xa3, SDL_SCANCODE_RCTRL}, {0xbc, SDL_SCANCODE_COMMA}, {0xbe, SDL_SCANCODE_PERIOD}, {0xbd, SDL_SCANCODE_MINUS},
        {0x2d, SDL_SCANCODE_INSERT}, {0x2e, SDL_SCANCODE_DELETE}, {0x24, SDL_SCANCODE_HOME}, {0x23, SDL_SCANCODE_END},
        {0x21, SDL_SCANCODE_PAGEUP}, {0x22, SDL_SCANCODE_PAGEDOWN}, {'0', SDL_SCANCODE_0}, {0x60, SDL_SCANCODE_KP_0},
    };
    if (key >= 'A' && key <= 'Z') {
        return SDL_SCANCODE_A + key - 'A';
    }
    if (key >= '1' && key <= '9') {
        return SDL_SCANCODE_1 + key - '1';
    }
    if (key >= 0x61 && key <= 0x69) {
        return SDL_SCANCODE_KP_1 + key - 0x61;
    }
    if (key >= 0x70 && key <= 0x7b) {
        return SDL_SCANCODE_F1 + key - 0x70;
    }
    for (const auto& known : KEYS) {
        if (known.key == key) {
            return known.scancode;
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

/** The controller's button that does the job of the game's now: in a menu, confirm and back may be on others. */
int GetPadButtonNow(int control) { return control < input::BUTTON_COUNT ? input::GetControls().buttons[control] : -1; }

bool HasPad() {
    for (int pad = 0; pad < input::REAL_PAD_COUNT; pad++) {
        if (input::GetPad(pad).connected) {
            return true;
        }
    }
    return input::GetMainPad() == input::PAD_COUNT;
}

}  // namespace

// Never "the GameCube's own pictures": this game's own are the console's.
bool buttonPromptsStyle(GlyphStyle* out) {
    if (!paper_cut::GetPromptStyle(out)) {
        *out = GlyphStyle::Switch;
    }
    return true;
}

GlyphSpec paper_cut::GetButtonLook(int control, GlyphStyle style, std::string* label) {
    GlyphSpec spec;
    spec.style = style;
    spec.face = GlyphFace::Other;
    label->clear();
    if (style == GlyphStyle::Keyboard) {
        *label = bindings::GetKeyName(control);
    } else if (const int button = GetPadButtonNow(control); button >= input::BUTTON_COUNT) {
        *label = bindings::GetPadButtonName(control);
    } else if (button >= 0) {
        spec.face = PAD_BUTTONS[button].face;
        if (spec.face == GlyphFace::Other) {
            *label = nativeButtonLabel(style, static_cast<uint32_t>(PAD_BUTTONS[button].button), 0);
        }
    }
    return spec;
}

int paper_cut::GetConsoleButton(int control) {
    const int now = GetPadButtonNow(control);
    if (now < 0 || now == bindings::GetPadButton(control)) {
        return control;
    }
    for (int other = 0; other < input::BUTTON_COUNT; other++) {
        if (bindings::GetPadButton(other) == now) {
            return other;
        }
    }
    return control;
}

void buttonPromptsPlan(GlyphStyle style, GlyphSpec specs[8], std::string labels[8]) {
    for (int row = 0; row < 8; row++) {
        GlyphSpec& spec = specs[row];
        if (style == GlyphStyle::Switch) {
            spec = GlyphSpec();
            spec.style = style;
            spec.face = CONSOLE_FACES[row < 4 ? paper_cut::GetConsoleButton(row) % 4 : row];
            labels[row].clear();
        } else {
            spec = paper_cut::GetButtonLook(CONTROLS[row], style, &labels[row]);
        }
        spec.label = labels[row].empty() ? nullptr : labels[row].c_str();
    }
}

// The other players' controllers show as player 1's do; the pictures for each are the GameCube game's.
bool buttonPromptsStyleFor(unsigned, GlyphStyle* out) { return buttonPromptsStyle(out); }
void buttonPromptsPlanFor(unsigned, GlyphStyle style, GlyphSpec specs[8], std::string labels[8]) { buttonPromptsPlan(style, specs, labels); }
bool buttonPromptsOwnIcons(unsigned) { return false; }

bool buttonPromptsAnyPad(GlyphStyle* style) {
    if (!portButtonsKeyboardShown() || !HasPad()) {
        return false;
    }
    *style = input::GetControls().controller == input::Controller_PlayStation ? GlyphStyle::PlayStation : GlyphStyle::Xbox;
    return true;
}

extern "C" {

int portButtonsKeyboardShown(void) {
    GlyphStyle style;
    return paper_cut::GetPromptStyle(&style) && style == GlyphStyle::Keyboard;
}

int portBindingsWhat(int action, int row, int pad, int* a, int* b) {
    *a = *b = 0;
    if (action >= 0 && action < PORT_BIND_COUNT) {  // Paper Cut's own (fast-forward, photo mode...): its table knows
        const bindact::Bind bind = pad == 0 ? bindact::keyValueBind(bindact::actionKey(action, 0)) : bindact::actionPad(action);
        *a = bind.a;
        *b = bind.b;
        switch (bind.type) {
            case bindact::Bind::Key: return 1;
            case bindact::Bind::Button: return 2;
            case bindact::Bind::Combo: return 3;
            case bindact::Bind::Axis: return 4;
            default: return 0;
        }
    }
    if (action >= 0 || row < 0 || row >= static_cast<int>(std::size(CONTROLS))) {
        return 0;
    }
    const int control = CONTROLS[row];
    if (pad == 0) {
        const input::Controls controls = input::GetControls();
        for (const uint8_t key : controls.keys[control]) {
            if (const int scancode = GetScancode(key); scancode != SDL_SCANCODE_UNKNOWN) {
                *a = scancode;
                return 1;
            }
        }
        return 0;
    }
    if (control >= input::BUTTON_COUNT) {  // the sticks: SDL's axes, whose up is negative
        const bool isRight = control >= input::Control_RightStickLeft;
        const int direction = control - (isRight ? input::Control_RightStickLeft : input::Control_StickLeft);  // left, up, right, down
        *a = (isRight ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX) + direction % 2;
        *b = direction < 2 ? -1 : 1;
        return 4;
    }
    // While the texts show the console's buttons, A is the console's A, wherever it is on the player's controller.
    GlyphStyle style;
    const bool isConsole = !paper_cut::GetPromptStyle(&style) || style == GlyphStyle::Switch;
    static const int CONSOLE[] = {1, 0, 3, 2};  // A, B, X and Y as the places of the four on an Xbox one
    const int button = !isConsole ? GetPadButtonNow(control) : control < 4 ? CONSOLE[paper_cut::GetConsoleButton(control) % 4] : control;
    if (button < 0) {
        return 0;
    }
    if (PAD_BUTTONS[button].button < 0) {
        *a = PAD_BUTTONS[button].face == GlyphFace::LeftTrigger ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        *b = 1;
        return 4;
    }
    *a = PAD_BUTTONS[button].button;
    return 2;
}

int portBindingsPadUsableOn(int, int) { return 0; }

// The GameCube game's numbers and sizes of its icons. This game's text knows them by name only (text_tags.cpp), and puts
// them on the line itself.
int portIconCStick(void) { return -1; }
int portIconFontSize(int, int*, int*) { return 0; }
int msgIconStr2ID(const char*) { return -1; }

}  // extern "C"
