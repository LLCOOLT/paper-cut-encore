// Settings > Controls > Bindings: the keys and the controller's buttons, of the game (features/bindings) and of Paper Cut's
// actions (bind_actions.h). A cell is chosen, then the key or button is pressed. On the settings page it is a table; the
// Start menu has the same as a list in the game's window.
#include "comfort_bindings.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_timer.h>
#include <imgui.h>
#include <stdio.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "bind_actions.h"
#include "bind_names.h"
#include "bindings/bindings.h"
#include "comfort_binding_profiles.h"
#include "controllers_pads.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/keys.h"
#include "pce/controls.h"
#include "pce/hotkeys.h"
#include "pce/input.h"
#include "pce/pads.h"
#include "port/controls_glance.h"
#include "port/savestate.h"
#include "port/settings.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "tool_kit/tools.h"

namespace {

using namespace pce;

const char WAITS[] = "Close the menu: it begins as soon as Mario can walk.";

/** The game's controls in the order they are shown, by input::Control. */
const int CONTROLS[] = {0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 13, 15, 12, 14, 17, 19, 16, 18, 21, 23, 20, 22, 4, 5};

/** The actions that do something in this game. */
const int ACTIONS[] = {
    PORT_BIND_SETTINGS,     PORT_BIND_DISPLAY_MODE, PORT_BIND_VOLUME_DOWN, PORT_BIND_VOLUME_UP, PORT_BIND_MUTE,
    PORT_BIND_FAST_FORWARD, PORT_BIND_FF_TOGGLE,  PORT_BIND_REWIND,     PORT_BIND_QUICK_SWAP, PORT_BIND_WALK_BOOST,  PORT_BIND_ITEM_WHEEL,
    PORT_BIND_STICK_SPIN,   PORT_BIND_SPIN_DASH,   PORT_BIND_AC_AUTO,    PORT_BIND_PHOTO,      PORT_BIND_SCREENSHOT,  PORT_BIND_CLIP,
    PORT_BIND_SAVE_STATE,   PORT_BIND_LOAD_STATE, PORT_BIND_QUICK_SAVE, PORT_BIND_QUICK_LOAD,  PORT_BIND_FRAME_HOLD,
    PORT_BIND_FRAME_STEP,   PORT_BIND_MESSAGE_LOG, PORT_BIND_BATTLE_LOG, PORT_BIND_BATTLE_STATUS, PORT_BIND_WHERE_AM_I, PORT_BIND_ASK_KERSTI,
    PORT_BIND_TEX_DUMP,     PORT_BIND_PARTNER_HINT, PORT_BIND_PING,       PORT_BIND_NOTE_READ,  PORT_BIND_REMAKE_LOOK, PORT_BIND_LUA_CONSOLE, PORT_BIND_LAUNCHER,
};

struct Row {
    bool isAction;
    int number;  // input::Control, or PORT_BIND_*
};

std::vector<Row> GetRows(bool isAction) {
    std::vector<Row> rows;
    if (isAction) {
        for (int action : ACTIONS) {
            rows.push_back({true, action});
        }
    } else {
        for (int control : CONTROLS) {
            rows.push_back({false, control});
        }
    }
    return rows;
}

std::string GetName(const Row& row) {
    return row.isAction ? std::string(portTr(bindact::kActions[row.number].name)) : bindings::GetControlName(row.number);
}

const int CELL_SECOND_BUTTON = bindings::CELL_SECOND_BUTTON, COLUMNS = CELL_SECOND_BUTTON + 1;
bool IsButtonCell(int cell) { return cell == bindings::CELL_BUTTON || cell == CELL_SECOND_BUTTON; }

bool HasCell(const Row& row, int cell) { return row.isAction || bindings::HasCell(row.number, cell); }

std::string GetCellText(const Row& row, int cell) {
    std::string text;
    if (row.isAction) {
        const bindact::Bind bind = IsButtonCell(cell) ? bindact::actionPad(row.number, cell == CELL_SECOND_BUTTON ? 1 : 0)
                                                      : bindact::keyValueBind(bindact::actionKey(row.number, cell));
        const bool isPlayStation = input::GetControls().controller == input::Controller_PlayStation;
        if (bind.type != bindact::Bind::None) {
            text = bindact::bindName(bind, isPlayStation ? GlyphStyle::PlayStation : GlyphStyle::Xbox);
        }
    } else if (bindings::GetCell(row.number, cell) != (IsButtonCell(cell) ? -1 : 0)) {
        text = bindings::GetCellName(row.number, cell);
    }
    return text.empty() ? portTr("(none)") : text;
}

void SetAction(int action, int cell, const bindact::Bind& bind) {
    const bindact::ActionSettings& set = bindact::sSet[action];
    if (cell == CELL_SECOND_BUTTON) {
        *set.pad2 = bindact::padValue(bind);
    } else if (cell == bindings::CELL_BUTTON) {
        *set.pad = bindact::padValue(bind);
        if (int* isOwn = bindact::wheelOwn(action)) {
            *isOwn = 1;
        }
    } else {
        *(cell == bindings::CELL_SECOND_KEY ? set.key2 : set.key) = bindact::keyValue(bind);
    }
    portSettingsApply();
    portSettingsSaveSoon();
}

void Clear(const Row& row, int cell) {
    if (row.isAction) {
        SetAction(row.number, cell, bindact::Bind());
    } else {
        bindings::SetCell(row.number, cell, IsButtonCell(cell) ? -1 : 0);
    }
}

void Reset(const Row& row) {
    if (!row.isAction) {
        bindings::ResetControl(row.number);
        return;
    }
    for (int cell = 0; cell < bindings::CELL_COUNT; cell++) {
        SetAction(row.number, cell, bindact::actionDefault(row.number, cell));
    }
    SetAction(row.number, CELL_SECOND_BUTTON, bindact::Bind());
    if (int* isOwn = bindact::wheelOwn(row.number)) {
        *isOwn = 0;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Asking for a key or button
// ---------------------------------------------------------------------------------------------------------------------

struct Question {
    enum State { NONE, LETTING_GO, WAITING, CLOSING } state = NONE;
    Row row = {};
    int cell = 0;
    int frames = 0;
    std::vector<int> pressed;  // the buttons (SDL's), in the order they went down
    int held = 0;              // how long the menu button is down
    int modifier = 0;          // a modifier's key that is down alone
};
Question s_Question;
std::string s_Said;  // why the last answer wasn't taken

const int FRAMES_TO_ANSWER = 30 * 8, FRAMES_TO_LEAVE = 45;

/** SDL's buttons, by their place in input::Button; the triggers are axes there. */
const int PAD_BUTTONS[] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1, -1, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
};
const int BUTTONS = sizeof(PAD_BUTTONS) / sizeof(PAD_BUTTONS[0]);
/** A stick's direction by its place in input::Control: left, up, right, down of the left one, then of the right. SDL's up is negative. */
bindact::Bind GetStickBind(int place) {
    const int way = place - input::Control_StickLeft;
    return bindact::Bind{bindact::Bind::Axis, (way < 4 ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_RIGHTX) + way % 2, way % 4 < 2 ? -1 : 1};
}
const int PLACE_ZL = 8, PLACE_ZR = 9, PLACE_PLUS = 10;

/** The launcher draws its pages before the game runs: nobody but its window knows then what is held. */
Uint64 s_LauncherTime = 0;
bool IsInLauncher() { return s_LauncherTime != 0 && SDL_GetTicks() - s_LauncherTime < 500; }

bool IsScancodeHeld(int scancode) {
    if (!IsInLauncher()) {
        return bindact::hostKeyHeld(scancode);
    }
    int count = 0;
    const bool* const keys = SDL_GetKeyboardState(&count);
    return scancode > 0 && scancode < count && keys[scancode];
}

bool IsKeyHeld(int key) { return IsInLauncher() ? IsScancodeHeld(paper_cut::GetScancode(key)) : input::IsKeyHeld(key); }

/** The modifiers that are held, as a binding keeps them. */
int GetModifiers() {
    if (!IsInLauncher()) {
        return bindact::hostModsHeld();
    }
    int modifiers = 0;
    for (int scancode = SDL_SCANCODE_LCTRL; scancode <= SDL_SCANCODE_RGUI; scancode++) {
        modifiers |= IsScancodeHeld(scancode) ? bindact::modBit(scancode) : 0;
    }
    return modifiers;
}

/** What is held on the launcher's controllers, which it has open for its own pages. */
uint32_t GetLauncherButtons() {
    uint32_t buttons = 0;
    int count = 0;
    SDL_JoystickID* const pads = SDL_GetGamepads(&count);
    for (int i = 0; pads != nullptr && i < count; i++) {
        SDL_Gamepad* const pad = SDL_GetGamepadFromID(pads[i]);
        for (int place = 0; pad != nullptr && place < BUTTONS; place++) {
            const bool isDown = place == PLACE_ZL || place == PLACE_ZR
                                    ? SDL_GetGamepadAxis(pad, place == PLACE_ZL ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000
                                    : SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(PAD_BUTTONS[place]));
            buttons |= isDown ? 1u << place : 0;
        }
    }
    SDL_free(pads);
    return buttons;
}

/** Windows' number of a key that is down (0: none); the mouse's buttons, the first ones, are no keys. */
int GetKeyDown() {
    for (int key = 0x08; key < 0xe0; key++) {
        // Shift, Ctrl and Alt also have a number for either of the two, which says less.
        if ((key < 0x10 || key > 0x12) && IsKeyHeld(key)) {
            return key;
        }
    }
    return 0;
}

/** The scancodes that are held; the ones that only modify last. */
int GetScancodeDown(bool isModifier) {
    for (int scancode = SDL_SCANCODE_A; scancode <= SDL_SCANCODE_RGUI; scancode++) {
        if ((bindact::modBit(scancode) != 0) == isModifier && IsScancodeHeld(scancode)) {
            return scancode;
        }
    }
    return 0;
}

uint32_t GetButtonsDown() {
    if (IsInLauncher()) {
        return GetLauncherButtons();
    }
    uint32_t buttons = input::GetMainPadState().buttons & ((1u << BUTTONS) - 1);  // (of a kind without a number, too)
    for (int pad = 0; pad < input::REAL_PAD_COUNT; pad++) {
        const input::PlayerState state = input::GetPad(pad);
        buttons |= state.connected ? state.buttons & ((1u << BUTTONS) - 1) : 0;
    }
    return buttons;
}

// --- A key or button that another row has already: both keep it, the two change places, or all stays as it was ---

struct Clash {
    bool isOpen = false;
    Row row = {}, other = {};
    int cell = 0, otherCell = 0;
    bindact::Bind wanted, had;
};
Clash s_Clash;

/** The directions the sticks are pushed in, for a row of the game: an action's can only be buttons. */
uint32_t GetSticksDown(const Row& row) {
    if (row.isAction || IsInLauncher()) {
        return 0;
    }
    const input::PlayerState state = input::GetMainPadState();
    return input::GetStickPlaces(state.leftX, state.leftY, state.rightX, state.rightY);
}

/** Windows' number of a key, or a button's place, for one of the game's own rows; -1: it can't have this. */
int GetGameValue(const bindact::Bind& bind, int cell) {
    if (bind.type == bindact::Bind::None) {
        return IsButtonCell(cell) ? -1 : 0;
    }
    if (bind.type == bindact::Bind::Key && bind.b == 0) {
        for (int key = 1; key < 0x100; key++) {
            if (paper_cut::GetScancode(key) == bind.a) {
                return key;
            }
        }
    }
    if (bind.type == bindact::Bind::Axis && bindact::isTrigger(bind.a)) {
        return bind.a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? PLACE_ZL : PLACE_ZR;
    }
    for (int stick = input::Control_StickLeft; bind.type == bindact::Bind::Axis && stick < input::CONTROL_COUNT; stick++) {
        if (GetStickBind(stick) == bind) {
            return stick;
        }
    }
    const int* const place = bind.type == bindact::Bind::Button ? std::find(PAD_BUTTONS, PAD_BUTTONS + BUTTONS, bind.a) : PAD_BUTTONS + BUTTONS;
    return place != PAD_BUTTONS + BUTTONS ? static_cast<int>(place - PAD_BUTTONS) : -1;
}

bindact::Bind GetBind(const Row& row, int cell) {
    if (row.isAction) {
        return IsButtonCell(cell) ? bindact::actionPad(row.number, cell == CELL_SECOND_BUTTON ? 1 : 0) : bindact::keyValueBind(bindact::actionKey(row.number, cell));
    }
    const int value = bindings::GetCell(row.number, cell);
    if (!IsButtonCell(cell)) {
        return value != 0 ? bindact::keyBind(paper_cut::GetScancode(value)) : bindact::Bind();
    }
    return value < 0                                ? bindact::Bind()
           : value >= input::Control_StickLeft      ? GetStickBind(value)
           : value == PLACE_ZL || value == PLACE_ZR ? bindact::Bind{bindact::Bind::Axis, value == PLACE_ZL ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1}
                                                    : bindact::Bind{bindact::Bind::Button, PAD_BUTTONS[value], 0};
}

/** Gives the row this and takes it from nobody. */
bool Put(const Row& row, int cell, const bindact::Bind& bind) {
    if (row.isAction) {
        SetAction(row.number, cell, bind);
        return true;
    }
    const int value = GetGameValue(bind, cell);
    return (bind.type == bindact::Bind::None || value >= 0) && bindings::SetCell(row.number, cell, value, true);
}

/** An answer: put in, or asked about when another row has it. False: the row can't have it. */
bool Take(const Row& row, int cell, const bindact::Bind& bind) {
    s_Clash = Clash();
    for (const bool isAction : {false, true}) {
        for (const Row& other : GetRows(isAction)) {
            for (int column = 0; column < COLUMNS; column++) {
                const bool isItself = other.isAction == row.isAction && other.number == row.number;
                if (IsButtonCell(column) != IsButtonCell(cell) || (isItself && column == cell) || !HasCell(other, column) || !(GetBind(other, column) == bind)) {
                    continue;
                }
                if (isItself) {  // (from its one column to the other)
                    Put(other, column, bindact::Bind());
                    return Put(row, cell, bind);
                }
                s_Clash.isOpen = true;
                s_Clash.row = row;
                s_Clash.cell = cell;
                s_Clash.other = other;
                s_Clash.otherCell = column;
                s_Clash.wanted = bind;
                s_Clash.had = GetBind(row, cell);
                return true;
            }
        }
    }
    return Put(row, cell, bind);
}

std::string GetClashText() {
    const bool isPlayStation = input::GetControls().controller == input::Controller_PlayStation;
    const std::string name = bindact::bindName(s_Clash.wanted, isPlayStation ? GlyphStyle::PlayStation : GlyphStyle::Xbox);
    char text[400];
    snprintf(text, sizeof(text), portTr(s_Clash.other.isAction ? "%s is already %s." : "%s is already the game's %s button."), name.c_str(), GetName(s_Clash.other).c_str());
    std::string all = text;
    if (!s_Clash.other.isAction && s_Clash.row.isAction) {
        all += std::string("\n") + portTr("Kept for both, the game's button wins and the action does nothing.");
    }
    return all;
}

/** What the other row would get: a game's button can't be two at once, nor a key with Ctrl. */
bool CanSwap() { return s_Clash.other.isAction || s_Clash.had.type == bindact::Bind::None || GetGameValue(s_Clash.had, s_Clash.otherCell) > 0 || s_Clash.had.type == bindact::Bind::Button; }

void SolveClash(bool isSwapped) {
    const Clash clash = s_Clash;
    s_Clash = Clash();
    if (isSwapped) {
        Put(clash.other, clash.otherCell, clash.had);
    }
    Put(clash.row, clash.cell, clash.wanted);
}

// --- An action that a newer version brought, whose first key the player has long given to something else ---

/** How many actions the version knew that ran last (they are only ever added at the end); 0: it didn't say. */
int* s_KnownActions = nullptr;

/** Whether the player put this into the cell: it isn't what is there at first. */
bool IsPlayers(const Row& row, int cell) {
    if (cell == CELL_SECOND_BUTTON) {
        return true;
    }
    if (row.isAction) {
        return !(GetBind(row, cell) == bindact::actionDefault(row.number, cell));
    }
    const input::Controls first = input::GetDefaultControls();
    return bindings::GetCell(row.number, cell) != (cell == bindings::CELL_BUTTON ? first.buttons[row.number] : first.keys[row.number][cell]);
}

/** Whether the player gave it to another row. */
bool IsTaken(const Row& row, int cell) {
    const bindact::Bind bind = GetBind(row, cell);
    for (const bool isAction : {false, true}) {
        for (const Row& other : GetRows(isAction)) {
            for (int column = 0; column < COLUMNS && (other.isAction != row.isAction || other.number != row.number); column++) {
                if (IsButtonCell(column) == IsButtonCell(cell) && HasCell(other, column) && GetBind(other, column) == bind && IsPlayers(other, column)) {
                    return true;
                }
            }
        }
    }
    return false;
}

/** Leaves such an action without the key, once, and says so: two things at one press would be worse. */
void CheckNewActions() {
    const int known = *s_KnownActions;
    if (known >= PORT_BIND_COUNT) {
        return;
    }
    *s_KnownActions = PORT_BIND_COUNT;
    std::string names, shown;
    for (const int action : ACTIONS) {
        const bindact::ActionRow& about = bindact::kActions[action];
        const std::string start = std::string("bind_") + about.id;
        bool isCleared = false;
        for (const int cell : {static_cast<int>(bindings::CELL_KEY), static_cast<int>(bindings::CELL_BUTTON)}) {
            const std::string setting = cell == bindings::CELL_BUTTON ? start + "_pad" : about.keySetting != nullptr ? about.keySetting : start + "_key";
            const Row row = {true, action};
            // (a key that the player's file has is the player's own, also where two share one)
            if (action >= known && portSettingsFileFound() != 0 && portSettingsFileHad(setting.c_str()) == 0 &&
                GetBind(row, cell).type != bindact::Bind::None && IsTaken(row, cell)) {
                SetAction(action, cell, bindact::Bind());
                isCleared = true;
            }
        }
        if (isCleared) {
            names += (names.empty() ? "" : ", ") + std::string(about.name);
            shown += (shown.empty() ? "" : ", ") + std::string(portTr(about.name));
        }
    }
    portSettingsSaveSoon();
    if (!names.empty()) {
        const char* const TEXT = "New actions left unbound, their keys being yours already: %s. Controls > Bindings.";
        char english[512];
        snprintf(english, sizeof(english), TEXT, names.c_str());
        fprintf(stderr, "[bindings] %s\n", english);
        portSaveStateNoticeMade(portTrf(TEXT, shown.c_str()), english);
    }
}

void End() {
    // Until all is up again, so that the answer does nothing else.
    s_Question.state = Question::CLOSING;
    s_Question.frames = 0;
}

void AnswerKey() {
    if (!s_Question.row.isAction) {
        if (const int key = GetKeyDown()) {
            const int scancode = paper_cut::GetScancode(key);
            s_Said = scancode != SDL_SCANCODE_UNKNOWN && Take(s_Question.row, s_Question.cell, bindact::keyBind(scancode)) ? "" : "This key can't be one of the game's.";
            End();
        }
        return;
    }
    if (const int scancode = GetScancodeDown(false)) {
        Take(s_Question.row, s_Question.cell, bindact::Bind{bindact::Bind::Key, scancode, GetModifiers()});
        End();
    } else if (const int modifier = GetScancodeDown(true)) {
        s_Question.modifier = modifier;
    } else if (s_Question.modifier != 0) {  // let go with no other key: it is the answer itself
        Take(s_Question.row, s_Question.cell, bindact::keyBind(s_Question.modifier));
        End();
    }
}

void AnswerButton() {
    const uint32_t down = GetButtonsDown() | GetSticksDown(s_Question.row);
    std::vector<int>& pressed = s_Question.pressed;
    for (int place = 0; place < input::CONTROL_COUNT; place++) {
        if ((down & 1u << place) != 0 && std::find(pressed.begin(), pressed.end(), place) == pressed.end()) {
            pressed.push_back(place);
        }
    }
    // The menu button held for a while leaves all as it was; let go before, it is an answer like the others.
    if (pressed.size() == 1 && pressed[0] == PLACE_PLUS && down != 0) {
        if (++s_Question.held > FRAMES_TO_LEAVE) {
            End();
        }
        return;
    }
    if (pressed.empty() || (down != 0 && s_Question.row.isAction)) {
        return;  // an action's can be two together, so what counts is what was down until all were let go
    }
    if (!s_Question.row.isAction) {
        pressed.resize(1);
    }
    const auto isTrigger = [](int place) { return place == PLACE_ZL || place == PLACE_ZR; };
    bindact::Bind bind;
    if (pressed.size() == 1 && isTrigger(pressed[0])) {
        const int axis = pressed[0] == PLACE_ZL ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        bind = bindact::Bind{bindact::Bind::Axis, axis, 1};
    } else if (pressed.size() == 1 && pressed[0] >= input::Control_StickLeft) {
        bind = GetStickBind(pressed[0]);
    } else if (pressed.size() == 1) {
        bind = bindact::Bind{bindact::Bind::Button, PAD_BUTTONS[pressed[0]], 0};
    } else if (pressed.size() == 2 && !isTrigger(pressed[0]) && !isTrigger(pressed[1])) {
        bind = bindact::Bind{bindact::Bind::Combo, PAD_BUTTONS[pressed[0]], PAD_BUTTONS[pressed[1]]};
    }
    if (bind.type != bindact::Bind::None) {
        Take(s_Question.row, s_Question.cell, bind);
        s_Said.clear();
    } else {
        s_Said = "One button, or two that aren't triggers.";
    }
    End();
}

void Ask(const Row& row, int cell) {
    s_Question = Question();
    s_Question.row = row;
    s_Question.cell = cell;
    s_Question.state = Question::LETTING_GO;
    s_Said.clear();
}

void UpdateQuestion() {
    s_Question.frames++;
    const bool isUp = GetKeyDown() == 0 && GetButtonsDown() == 0 && (!IsButtonCell(s_Question.cell) || GetSticksDown(s_Question.row) == 0);
    switch (s_Question.state) {
    case Question::NONE: break;
    case Question::LETTING_GO:
        if (isUp || s_Question.frames > FRAMES_TO_ANSWER) {  // (a button that is stuck: what comes on top of it counts)
            s_Question.state = Question::WAITING;
            s_Question.frames = 0;
        }
        break;
    case Question::WAITING:
        if (s_Question.frames > FRAMES_TO_ANSWER) {
            End();
        } else if (IsButtonCell(s_Question.cell)) {
            AnswerButton();
        } else {
            AnswerKey();
        }
        break;
    case Question::CLOSING:
        if (isUp || s_Question.frames > FRAMES_TO_ANSWER) {
            s_Question.state = Question::NONE;
        }
        break;
    }
}

const char* GetQuestionText() {
    const bool isButton = IsButtonCell(s_Question.cell);
    return s_Question.row.isAction ? isButton ? "Press a button (or two)..." : "Press a key (or a combination)..."
           : isButton              ? "Press a button..."
                                   : "Press a key...";
}

keys::Filter s_Filter([] { return s_Question.state != Question::NONE; }, keys::KeepAll);

// ---------------------------------------------------------------------------------------------------------------------
// The table of the settings page
// ---------------------------------------------------------------------------------------------------------------------

/** True when a cell was chosen. */
bool DrawTable(bool isAction) {
    if (!ImGui::BeginTable("table", COLUMNS + 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        return false;
    }
    bool isAsked = false;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.6f);
    ImGui::TableSetupColumn(portTr("Key"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn(portTr("Second key"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn(portTr("Controller"), ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn(portTr("Second button"), ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableHeadersRow();
    for (const Row& row : GetRows(isAction)) {
        ImGui::PushID(row.number);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextWrapped("%s", GetName(row).c_str());
        for (int cell = 0; cell < COLUMNS; cell++) {
            ImGui::TableNextColumn();
            ImGui::PushID(cell);
            ImGui::BeginDisabled(!HasCell(row, cell));
            const std::string text = HasCell(row, cell) ? GetCellText(row, cell) : "-";
            if (ImGui::Button((text + "###cell").c_str(), ImVec2(-FLT_MIN, 0.0f))) {
                Ask(row, cell);
                isAsked = true;
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right) || (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete, false))) {
                Clear(row, cell);
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::TableNextColumn();
        if (ImGui::SmallButton(portTrLabel("Reset##row"))) {
            Reset(row);
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    return isAsked;
}

void Draw(int) {
    ImGui::PushID("bindings");
    portui::hint("Choose, then press the key or button. Right-click or Delete: none.");
    static int s_IsAction = 0;
    ImGui::RadioButton(portTrLabel("The game's##game"), &s_IsAction, 0);
    ImGui::SameLine();
    ImGui::RadioButton(portTrLabel("Paper Cut's own##actions"), &s_IsAction, 1);
    if (s_IsAction != 0) {
        portui::hint("A key or button that also plays the game does nothing here: hold two buttons, or take a free one.");
    }
    if (!s_Said.empty()) {
        ImGui::TextWrapped("%s", portTr(s_Said.c_str()));
    }
    if (DrawTable(s_IsAction != 0)) {
        ImGui::OpenPopup("ask");
    }
    if (ImGui::BeginPopupModal("ask", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoNav)) {
        ImGui::TextUnformatted(GetName(s_Question.row).c_str());
        ImGui::TextUnformatted(portTr(GetQuestionText()));
        if (s_Question.state == Question::NONE) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (s_Clash.isOpen && s_Question.state == Question::NONE && !ImGui::IsPopupOpen("clash")) {
        ImGui::OpenPopup("clash");
    }
    if (ImGui::BeginPopupModal("clash", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        if (s_Clash.isOpen) {
            ImGui::TextUnformatted(GetClashText().c_str());
        }
        ImGui::BeginDisabled(!CanSwap());
        if (ImGui::Button(portTrLabel("Swap"))) {
            SolveClash(true);
        }
        ImGui::EndDisabled();
        portui::sameLineOrButton(portTrLabel("Keep both"));
        if (ImGui::Button(portTrLabel("Keep both"))) {
            SolveClash(false);
        }
        ImGui::SameLine();
        if (ImGui::Button(portTrLabel("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            s_Clash = Clash();
        }
        if (!s_Clash.isOpen) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (portui::button(portTrLabel("Reset all##bindings"))) {
        for (const Row& row : GetRows(s_IsAction != 0)) {
            Reset(row);
        }
    }
    paper_cut::DrawBindingProfiles();
    ImGui::PopID();
}

/** Controls at a glance: the same rows to read, each with its key and its button. */
int GetGlanceRows(PortPauseRow* out, int max) {
    int count = 0;
    for (const bool isAction : {false, true}) {
        if (count < max) {
            out[count++] = portPauseRow(isAction ? "Paper Cut's" : "The game's buttons", nullptr, nullptr, -1, PORT_PAUSE_ROW_HEADING);
        }
        for (const Row& row : GetRows(isAction)) {
            if (count >= max) {
                break;
            }
            PortPauseRow line = portPauseRow(nullptr, "Change them on the Bindings page.", nullptr, count);
            snprintf(line.text, sizeof(line.text), "%s", GetName(row).c_str());
            snprintf(line.value, sizeof(line.value), "%s / %s", GetCellText(row, bindings::CELL_KEY).c_str(),
                     HasCell(row, bindings::CELL_BUTTON) ? GetCellText(row, bindings::CELL_BUTTON).c_str() : "-");
            out[count++] = line;
        }
    }
    return count;
}

const bool s_IsAdded = [] {
    gPortControlsGlanceRows = GetGlanceRows;
    s_KnownActions = portSettingsDeclare("bindings_known", 0, 0, 1000);
    portSettingsAddSection("Controls", "Bindings",
                           "Every key and controller button: the game's, and Paper Cut's own shortcuts.", 0, Draw,
                           "rebind remap keys keyboard buttons controller shortcuts hotkeys");
    return true;
}();

// ---------------------------------------------------------------------------------------------------------------------
// The list in the game's window
// ---------------------------------------------------------------------------------------------------------------------

std::u16string ToWide(const std::string& text) { return features::ToWide(text); }

/** The page that says what to press, over the row's: it goes when there is an answer. */
void OpenQuestion(const Row& row, int cell) {
    Ask(row, cell);
    features::Page page;
    page.text = [row] { return ToWide(GetName(row) + "\n" + portTr(GetQuestionText())); };
    page.rows = [] { return std::vector<features::Page::Row>(); };
    features::OpenPage(page);
}

void OpenRow(const Row& row) {
    features::Page page;
    page.text = [row] { return ToWide(GetName(row) + (s_Said.empty() ? "" : std::string("\n") + portTr(s_Said.c_str()))); };
    page.rows = [row] {
        static const char* const NAMES[] = {"Key", "Second key", "Controller", "Second button"};
        std::vector<features::Page::Row> rows;
        for (int cell = 0; cell < COLUMNS; cell++) {
            if (HasCell(row, cell)) {
                rows.push_back({ToWide(std::string(portTr(NAMES[cell])) + ": " + GetCellText(row, cell)), [row, cell] { OpenQuestion(row, cell); }});
            }
        }
        rows.push_back({ToWide(portTr("Reset")), [row] { Reset(row); }});
        return rows;
    };
    features::OpenPage(page);
}

void OpenList(bool isAction) {
    features::Page page;
    page.text = [] { return ToWide(portTr("Bindings")); };
    page.rows = [isAction] {
        std::vector<features::Page::Row> rows;
        for (const Row& row : GetRows(isAction)) {
            rows.push_back({ToWide(GetName(row) + ": " + GetCellText(row, 0) + ", " + (HasCell(row, 2) ? GetCellText(row, 2) : "-")),
                            [row] { s_Said.clear(); OpenRow(row); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

bool s_IsWanted = false;

features::EachFrame s_Frame([] {
    CheckNewActions();
    const bool wasAsking = s_Question.state != Question::NONE;
    UpdateQuestion();
    if (wasAsking && s_Question.state == Question::NONE && features::IsPageOpen()) {
        features::ClosePage();
        if (s_Clash.isOpen) {
            features::Page page;
            page.text = [] { return ToWide(s_Clash.isOpen ? GetClashText() : std::string()); };
            page.rows = [] {
                std::vector<features::Page::Row> rows;
                if (s_Clash.isOpen && CanSwap()) {
                    rows.push_back({ToWide(portTr("Swap")), [] { SolveClash(true); features::ClosePage(); }});
                }
                rows.push_back({ToWide(portTr("Keep both")), [] { SolveClash(false); features::ClosePage(); }});
                rows.push_back({ToWide(portTr("Cancel")), [] { s_Clash = Clash(); features::ClosePage(); }});
                return rows;
            };
            features::OpenPage(page);
        }
    }
    if (s_IsWanted && features::IsFieldFree() && !features::IsPageOpen()) {
        s_IsWanted = false;
        features::Page page;
        page.text = [] { return ToWide(portTr("Every key and controller button: the game's, and Paper Cut's own shortcuts.")); };
        page.rows = [] {
            return std::vector<features::Page::Row>{{ToWide(portTr("The game's")), [] { OpenList(false); }},
                                                    {ToWide(portTr("Paper Cut's own")), [] { OpenList(true); }},
                                                    {ToWide(portTr("Profiles")), paper_cut::OpenBindingProfiles}};
        };
        features::OpenPage(page);
    }
});

}  // namespace

extern "C" {

/** Once a frame of the launcher: its Bindings page asks as the one in the game does. */
void portBindingsLauncherFrame(void) {
    s_LauncherTime = SDL_GetTicks();
    UpdateQuestion();
}

// While a key or button is asked for it does nothing else: neither the way back nor another tab.
int portBindingsAsking(void) { return s_Question.state != Question::NONE ? 1 : 0; }
int portBindingsCapturing(void) { return portBindingsAsking(); }

}  // extern "C"

namespace pce {
namespace paper_cut {

std::vector<std::string> GetBindingLines() {
    std::vector<std::string> lines;
    for (int control : CONTROLS) {
        for (int cell = 0; cell < COLUMNS; cell++) {
            if (bindings::HasCell(control, cell)) {
                lines.push_back("game " + std::to_string(control) + " " + std::to_string(cell) + " " + std::to_string(bindings::GetCell(control, cell)));
            }
        }
    }
    for (int action : ACTIONS) {
        const bindact::ActionSettings& set = bindact::sSet[action];
        const int* const values[] = {set.key, set.key2, set.pad, bindact::wheelOwn(action), set.pad2};
        for (int i = 0; i < 5; i++) {
            if (values[i] != nullptr) {
                lines.push_back("action " + std::to_string(action) + " " + std::to_string(i) + " " + std::to_string(*values[i]));
            }
        }
    }
    return lines;
}

void SetBindingLines(const std::vector<std::string>& lines) {
    for (const std::string& line : lines) {
        int row, cell, value;
        if (sscanf(line.c_str(), "game %d %d %d", &row, &cell, &value) == 3) {
            if (std::find(std::begin(CONTROLS), std::end(CONTROLS), row) != std::end(CONTROLS) && cell >= 0 && cell < COLUMNS &&
                bindings::HasCell(row, cell) && bindings::GetCell(row, cell) != value) {
                bindings::SetCell(row, cell, value);
            }
        } else if (sscanf(line.c_str(), "action %d %d %d", &row, &cell, &value) == 3 && std::find(std::begin(ACTIONS), std::end(ACTIONS), row) != std::end(ACTIONS)) {
            const bindact::ActionSettings& set = bindact::sSet[row];
            int* const values[] = {set.key, set.key2, set.pad, bindact::wheelOwn(row), set.pad2};
            if (cell >= 0 && cell < 5 && values[cell] != nullptr) {
                *values[cell] = value;
            }
        }
    }
    portSettingsApply();
    portSettingsSaveSoon();
}

bool IsAskingForButton() { return s_Question.state != Question::NONE; }

const char* OpenBindings() {
    if (!tools::IsInGame()) {
        return "Start it in the field, with a file loaded.";
    }
    s_IsWanted = true;
    return WAITS;
}

}  // namespace paper_cut
}  // namespace pce
