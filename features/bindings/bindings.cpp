// Tells the host which key and which button of the controller does what. The options are in three folders, because each
// is a page of the menu: bindings, bindings_second and bindings_pad.
#include "bindings.h"

#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "controller_light/controller_light.h"
#include "controllers/controllers.h"
#include "encore/features.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "free_camera/free_camera.h"
#include "haptics/haptics.h"
#include "hid/manager.h"
#include "item_wheel/item_wheel.h"
#include "menu_buttons/menu_buttons.h"
#include "menu_mouse/menu_mouse.h"
#include "music_comfort/music_comfort.h"
#include "paper_cut/controllers_pads.h"
#include "partner_voices/partner_voices.h"
#include "partner_wheel/partner_wheel.h"
#include "pce/controls.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "port/settings.h"
#include "shared/shared.h"
#include "soundtrack/soundtrack.h"
#include "touch/touch.h"
#include "volume/volume.h"

namespace pce {
namespace bindings {
namespace {

using features::Option;

/** What the options call the game's buttons and stick directions, by input::Control. */
const char* const CONTROLS[input::CONTROL_COUNT] = {
    "a", "b", "x", "y", "stick_press", "right_stick_press", "l", "r", "zl", "zr", "plus", "minus",
    "dpad_left", "dpad_up", "dpad_right", "dpad_down",
    "stick_left", "stick_up", "stick_right", "stick_down",
    "right_stick_left", "right_stick_up", "right_stick_right", "right_stick_down",
};

struct Name {
    const char* choice;
    const char* text;
    int value;
};

/** The keys that aren't a letter, a digit, F1 to F12 or on the number pad, by Windows' numbers. */
const Name KEYS[] = {
    {"none", "None", 0}, {"up", "Arrow up", 0x26}, {"down", "Arrow down", 0x28}, {"left", "Arrow left", 0x25},
    {"right", "Arrow right", 0x27}, {"enter", "Enter", 0x0d}, {"space", "Space", 0x20}, {"backspace", "Backspace", 0x08},
    {"tab", "Tab", 0x09}, {"escape", "Escape", 0x1b}, {"left_shift", "Left Shift", 0xa0}, {"right_shift", "Right Shift", 0xa1},
    {"left_ctrl", "Left Ctrl", 0xa2}, {"right_ctrl", "Right Ctrl", 0xa3}, {"comma", "Comma", 0xbc}, {"period", "Period", 0xbe},
    {"minus", "Minus", 0xbd}, {"insert", "Insert", 0x2d}, {"delete", "Delete", 0x2e}, {"home", "Home", 0x24},
    {"end", "End", 0x23}, {"page_up", "Page up", 0x21}, {"page_down", "Page down", 0x22},
};

/** The controller's buttons, by their place in input::Button, and its sticks' directions, by theirs in input::Control. */
const Name BUTTONS[] = {
    {"none", "None", -1}, {"a", "A", 0}, {"b", "B", 1}, {"x", "X", 2}, {"y", "Y", 3}, {"ls", "Left stick pressed in", 4},
    {"rs", "Right stick pressed in", 5}, {"lb", "LB (L1)", 6}, {"rb", "RB (R1)", 7}, {"lt", "LT (L2)", 8}, {"rt", "RT (R2)", 9},
    {"start", "Start (Options)", 10}, {"back", "Back (Create)", 11}, {"left", "D-pad left", 12}, {"up", "D-pad up", 13},
    {"right", "D-pad right", 14}, {"down", "D-pad down", 15},
    {"ls_left", "Left stick left", 16}, {"ls_up", "Left stick up", 17}, {"ls_right", "Left stick right", 18}, {"ls_down", "Left stick down", 19},
    {"rs_left", "Right stick left", 20}, {"rs_up", "Right stick up", 21}, {"rs_right", "Right stick right", 22}, {"rs_down", "Right stick down", 23},
};

template <size_t N>
const Name* Find(const Name (&names)[N], const std::string& choice) {
    for (const Name& name : names) {
        if (choice == name.choice) {
            return &name;
        }
    }
    return nullptr;
}

/** The number of a key and what the menu calls it. */
int GetKey(const std::string& choice, std::string* text) {
    if (choice.size() == 1) {
        *text = features::ToCapitals(choice);
        return (*text)[0];
    }
    if (const Name* name = Find(KEYS, choice)) {
        *text = name->text;
        return name->value;
    }
    if (choice.compare(0, 3, "num") == 0) {
        *text = "Number pad " + choice.substr(3);
        return 0x60 + choice[3] - '0';
    }
    *text = features::ToCapitals(choice);  // F1 to F12
    return 0x70 + std::stoi(choice.substr(1)) - 1;
}

/** The option of each control in the three folders; null where there is none. */
struct Options {
    const Option* keys[input::CONTROL_COUNT][input::KEYS_EACH];
    const Option* buttons[input::BUTTON_COUNT];

    Options() {
        for (int i = 0; i < input::CONTROL_COUNT; i++) {
            keys[i][0] = features::FindOption(std::string("bindings.") + CONTROLS[i]);
            keys[i][1] = features::FindOption(std::string("bindings_second.") + CONTROLS[i]);
        }
        for (int i = 0; i < input::BUTTON_COUNT; i++) {
            buttons[i] = features::FindOption(std::string("bindings_pad.") + CONTROLS[i]);
        }
        SetNames();
    }

    /** Every key has the same name in every option, so the texts are made here and not written out in the texts' files. */
    void SetNames() const {
        std::string text;
        for (const auto& both : keys) {
            for (const Option* option : both) {
                for (size_t i = 0; option != nullptr && i < option->choices.size(); i++) {
                    GetKey(option->choices[i], &text);
                    SetName(*option, option->choices[i], text);
                }
            }
        }
        for (const Option* option : buttons) {
            for (size_t i = 0; option != nullptr && i < option->choices.size(); i++) {
                if (const Name* name = Find(BUTTONS, option->choices[i])) {
                    SetName(*option, option->choices[i], name->text);
                }
            }
        }
    }

    static void SetName(const Option& option, const std::string& choice, const std::string& text) {
        features::SetText(option.label + "_" + features::ToCapitals(choice), features::ToWide(text));
    }
};

const std::string& GetChoice(const Option& option) { return option.choices[features::GetSetting(option.key.c_str())]; }

const Options& GetOptions() {
    static const Options s_Options;
    return s_Options;
}

void ReadBindings(input::Controls* controls) {
    const Options& options = GetOptions();
    std::string text;
    for (int i = 0; i < input::CONTROL_COUNT; i++) {
        for (int k = 0; k < input::KEYS_EACH; k++) {
            if (const Option* option = options.keys[i][k]) {
                controls->keys[i][k] = static_cast<uint8_t>(GetKey(GetChoice(*option), &text));
            }
        }
    }
    for (int i = 0; i < input::BUTTON_COUNT; i++) {
        const Name* name = options.buttons[i] != nullptr ? Find(BUTTONS, GetChoice(*options.buttons[i])) : nullptr;
        if (name != nullptr) {
            controls->buttons[i] = static_cast<int8_t>(name->value);
        }
    }
    // Without these nobody could open the menu again and change them back, so they never go without a key.
    const input::Controls defaults = input::GetDefaultControls();
    for (int i : {0, 1, 2, 10, static_cast<int>(input::Control_StickLeft), static_cast<int>(input::Control_StickUp),
                  static_cast<int>(input::Control_StickRight), static_cast<int>(input::Control_StickDown)}) {
        if (controls->keys[i][0] == 0 && controls->keys[i][1] == 0) {
            memcpy(controls->keys[i], defaults.keys[i], sizeof(defaults.keys[i]));
        }
    }
}

u32 s_Frame = 0;
u32 s_Pressed = 0;

}  // namespace

void Press(u32 buttons) { s_Pressed |= buttons; }
u32 GetFrame() { return s_Frame; }

std::string GetKeyName(int button) {
    for (const Option* option : GetOptions().keys[button]) {
        std::string text;
        if (option != nullptr && GetKey(GetChoice(*option), &text) != 0) {
            return text;
        }
    }
    return std::string();
}

std::string GetKeyNames(int button) {
    std::string names;
    for (const Option* option : GetOptions().keys[button]) {
        std::string text;
        if (option != nullptr && GetKey(GetChoice(*option), &text) != 0) {
            names += (names.empty() ? "" : ", ") + text;
        }
    }
    return names;
}

int GetPadButton(int button) {
    const Option* option = GetOptions().buttons[button];
    const Name* name = option != nullptr ? Find(BUTTONS, GetChoice(*option)) : nullptr;
    return name != nullptr ? name->value : button;
}

std::string GetPadButtonName(int button) {
    const int place = GetPadButton(button);
    for (const Name& name : BUTTONS) {
        if (name.value == place && place >= 0) {
            return name.text;
        }
    }
    return std::string();
}

namespace {

const Option* GetCellOption(int control, int cell) {
    if (control < 0 || control >= input::CONTROL_COUNT || (cell == CELL_BUTTON && control >= input::BUTTON_COUNT)) {
        return nullptr;
    }
    const Options& options = GetOptions();
    return cell == CELL_BUTTON ? options.buttons[control] : options.keys[control][cell == CELL_SECOND_KEY ? 1 : 0];
}

/** The second button of the controller for one of the game's: its place and one more; 0: none. */
int* GetSecondButton(int control) {
    static int* const* const s_All = [] {
        static int* s_Buttons[input::BUTTON_COUNT];
        for (int i = 0; i < input::BUTTON_COUNT; i++) {
            s_Buttons[i] = portSettingsDeclare((std::string("pad2_") + CONTROLS[i] + "_p1").c_str(), 0, 0, input::CONTROL_COUNT);
        }
        return s_Buttons;
    }();
    return control >= 0 && control < input::BUTTON_COUNT ? s_All[control] : nullptr;
}

/** The key or button that a choice stands for, and its name. */
int GetChoiceValue(int cell, const std::string& choice, std::string* text) {
    if (cell != CELL_BUTTON) {
        return GetKey(choice, text);
    }
    const Name* name = Find(BUTTONS, choice);
    *text = name != nullptr ? name->text : "";
    return name != nullptr ? name->value : -1;
}

/** The number of the option's choice for a key or button, or -1. */
int FindChoice(const Option& option, int cell, int value) {
    std::string text;
    for (size_t i = 0; i < option.choices.size(); i++) {
        if (GetChoiceValue(cell, option.choices[i], &text) == value) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

}  // namespace

std::string GetControlName(int control) {
    const Option* option = GetCellOption(control, CELL_KEY);
    return option != nullptr ? shared::ToUtf8(shared::GetText(option->label)) : std::string();
}

bool HasCell(int control, int cell) {
    if (cell == CELL_SECOND_BUTTON) {
        return GetSecondButton(control) != nullptr;
    }
    return GetCellOption(control, cell) != nullptr;
}

int GetCell(int control, int cell) {
    if (cell == CELL_SECOND_BUTTON) {
        const int* const second = GetSecondButton(control);
        return second != nullptr ? *second - 1 : -1;
    }
    const Option* option = GetCellOption(control, cell);
    std::string text;
    return option != nullptr ? GetChoiceValue(cell, GetChoice(*option), &text) : cell == CELL_BUTTON ? -1 : 0;
}

std::string GetCellName(int control, int cell) {
    if (cell == CELL_SECOND_BUTTON) {
        const int place = GetCell(control, cell);
        const Name* const name = std::find_if(std::begin(BUTTONS), std::end(BUTTONS), [place](const Name& button) { return button.value == place; });
        return name != std::end(BUTTONS) && place >= 0 ? name->text : "";
    }
    const Option* option = GetCellOption(control, cell);
    std::string text;
    if (option != nullptr) {
        GetChoiceValue(cell, GetChoice(*option), &text);
    }
    return text;
}

bool SetCell(int control, int cell, int value, bool isKeptByBoth) {
    if (cell == CELL_SECOND_BUTTON) {
        int* const second = GetSecondButton(control);
        if (second == nullptr || value < -1 || value >= input::CONTROL_COUNT) {
            return false;
        }
        *second = value + 1;
        portSettingsSaveSoon();
        return true;
    }
    const Option* option = GetCellOption(control, cell);
    const int choice = option != nullptr ? FindChoice(*option, cell, value) : -1;
    if (choice < 0) {
        return false;
    }
    const int none = cell == CELL_BUTTON ? -1 : 0;
    for (int other = 0; other < input::CONTROL_COUNT && value != none && !isKeptByBoth; other++) {
        for (int column = 0; column < CELL_COUNT; column++) {
            const Option* its = (column == CELL_BUTTON) == (cell == CELL_BUTTON) ? GetCellOption(other, column) : nullptr;
            if (its != nullptr && its != option && GetCell(other, column) == value) {
                features::SetSetting(its->key, FindChoice(*its, column, none));
            }
        }
    }
    return features::SetSetting(option->key, choice);
}

void ResetControl(int control) {
    if (HasCell(control, CELL_SECOND_BUTTON)) {
        SetCell(control, CELL_SECOND_BUTTON, -1, true);
    }
    for (int cell = 0; cell < CELL_COUNT; cell++) {
        if (const Option* option = GetCellOption(control, cell)) {
            features::SetSetting(option->key, option->standard);
        }
    }
}

}  // namespace bindings
}  // namespace pce

void pce_ControlsFrame() {
    using namespace pce;
    bindings::s_Frame++;
    hid::g_Manager->m_PadHold |= bindings::s_Pressed;
    hid::g_Manager->m_PadTrigger |= bindings::s_Pressed;
    hid::g_Manager->m_PadRepeat |= bindings::s_Pressed;
    bindings::s_Pressed = 0;

    static input::Controls s_Controls = input::GetDefaultControls();
    if (bindings::s_Frame % 8 == 1) {  // a quarter of a second after a change is soon enough
        bindings::ReadBindings(&s_Controls);
        controllers::ReadOptions(&s_Controls);
    }
    input::Controls controls = s_Controls;
    controls.light = controller_light::GetColour();
    paper_cut::ApplyPads(&controls);
    menu_buttons::Apply(&controls);
    input::SetControls(controls);

    controllers::Update();
    volume::Update();
    haptics::Update();
    partner_wheel::Update();
    item_wheel::Update();
    touch::Update();
    soundtrack::Update();
    music_comfort::Update();
    partner_voices::Update();
    if (input::IsOverlayMenuOpen()) {
        return;
    }
    const input::Mouse mouse = input::TakeMouse();
    paper_cut::SendMouse(mouse);
    menu_mouse::Update();
    free_camera::Update(mouse);
}
