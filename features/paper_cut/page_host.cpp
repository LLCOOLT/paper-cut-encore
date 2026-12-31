#include "page_host.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <string>

#include "controllers_pads.h"
#include "encore/tools.h"
#include "framework/kit.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "pce/hotkeys.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "pce/typing.h"
#include "port/bindings.h"
#include "port/layout.h"
#include "port/levels.h"
#include "port/menu_buttons.h"
#include "port/pad_keyboard.h"
#include "port/resume.h"
#include "port/savestate.h"
#include "quick_resume/quick_resume.h"
#include "runs_results.h"
#include "port/settings.h"
#include "port/try_changes.h"
#include "save_states/slots.h"
#include "settings_tab.h"
#include "tool_kit/pad.h"
#include "touch_mouse.h"

int portMapEditorState();  // map_editor.cpp: 1 it has the controls, 2 its test play, 0 it isn't open

extern "C" void portSettingsEvent(const void* sdlEvent);  // settings_ui.cpp

extern "C" {
#include "port/ac_cue.h"
#include "port/widescreen.h"
#include "port/platform.h"
void PADBlockInput(bool block);
float aurora_get_fps(void);
}

namespace {

using namespace pce;

float s_Rate = 0.0f;

/** Called for each of the game's pictures. */
void CountPicture() {
    static std::chrono::steady_clock::time_point s_Since = std::chrono::steady_clock::now();
    static int s_Count = 0;
    s_Count++;
    const std::chrono::duration<float> passed = std::chrono::steady_clock::now() - s_Since;
    if (passed.count() >= 1.0f) {
        s_Rate = s_Count / passed.count();
        s_Count = 0;
        s_Since = std::chrono::steady_clock::now();
    }
}

bool s_IsBlocked = false;
bool s_IsTyping = false;  // a page of the game has a line to type in: the keys are letters

bool IsAnyKeyDown() {
    for (int key = 8; key < 0xff; key++) {
        if (tools::IsKeyDown(key)) {
            return true;
        }
    }
    return false;
}
int s_LetGoFrames = 0;  // what closed the page isn't pressed in the game, too

/** The page has the controls: the game's pad is empty for as long. */
tools::PadFilter s_Filter(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (s_IsBlocked || portMapEditorState() == 1 || (s_IsTyping && IsAnyKeyDown())) {
        *pad = tools::Pad();
        s_LetGoFrames = 1;
    } else if (s_LetGoFrames > 0) {
        // until everything is up
        s_LetGoFrames = pad->hold != 0 && s_LetGoFrames < 120 ? s_LetGoFrames + 1 : 0;
        *pad = tools::Pad();
    }
});

const struct {
    u32 button;
    ImGuiKey key;
} BUTTONS[] = {
    {hid::PAD_A, ImGuiKey_GamepadFaceDown},       {hid::PAD_B, ImGuiKey_GamepadFaceRight},   {hid::PAD_Y, ImGuiKey_GamepadFaceLeft},
    {hid::PAD_X, ImGuiKey_GamepadFaceUp},         {hid::PAD_L, ImGuiKey_GamepadL1},          {hid::PAD_R, ImGuiKey_GamepadR1},
    {hid::PAD_ZL, ImGuiKey_GamepadL2},            {hid::PAD_ZR, ImGuiKey_GamepadR2},         {hid::PAD_LEFT, ImGuiKey_GamepadDpadLeft},
    {hid::PAD_RIGHT, ImGuiKey_GamepadDpadRight},  {hid::PAD_UP, ImGuiKey_GamepadDpadUp},     {hid::PAD_DOWN, ImGuiKey_GamepadDpadDown},
    {hid::PAD_PLUS | hid::PAD_START, ImGuiKey_GamepadStart},
};

// Windows' numbers of the keys, as pce/hotkeys.h takes them on every system
const struct {
    int key;
    ImGuiKey to;
} KEYS[] = {
    {0x08, ImGuiKey_Backspace}, {0x09, ImGuiKey_Tab},       {0x0d, ImGuiKey_Enter},    {0x1b, ImGuiKey_Escape},   {0x20, ImGuiKey_Space},
    {0x21, ImGuiKey_PageUp},    {0x22, ImGuiKey_PageDown},  {0x23, ImGuiKey_End},      {0x24, ImGuiKey_Home},     {0x25, ImGuiKey_LeftArrow},
    {0x26, ImGuiKey_UpArrow},   {0x27, ImGuiKey_RightArrow}, {0x28, ImGuiKey_DownArrow}, {0x2e, ImGuiKey_Delete},
    {0x44, ImGuiKey_D},         {0x45, ImGuiKey_E},         {0x51, ImGuiKey_Q},        {0x53, ImGuiKey_S},        {0x57, ImGuiKey_W},
    {0x41, ImGuiKey_A},         {0x43, ImGuiKey_C},         {0x56, ImGuiKey_V},        {0x58, ImGuiKey_X},        {0x5a, ImGuiKey_Z},
};
const int KEY_SHIFT = 0x10, KEY_CONTROL = 0x11, MOUSE_LEFT = 0x01, MOUSE_RIGHT = 0x02;

bool HasControls() { return portSettingsIsOpen() != 0 || portSettingsBoxUp() != 0 || s_IsBlocked; }

/** The map editor draws its panel and takes clicks on the room by itself. The controller comes to it as SDL's events. */
bool IsEditing() { return portMapEditorState() == 1 && !HasControls(); }

/** The editor's keys, as events of SDL's: the window is the host's, so SDL has none. In test play, too, for the key that ends it,
    and F4 in a level, which begins it again. */
void SendEditorKeys() {
    static bool s_WasHeld[256] = {};
    static bool s_WasOpen = false;
    const bool wasOpen = s_WasOpen;
    const bool isEditor = portMapEditorState() != 0;
    s_WasOpen = isEditor || portLevelPlaying() != 0;
    if (!s_WasOpen) {
        return;
    }
    const bool isWanted = wasOpen && !HasControls();  // (the key that opened it isn't pressed in it, too)
    const bool isShift = input::IsKeyHeld(KEY_SHIFT), isControl = input::IsKeyHeld(KEY_CONTROL);
    for (int key = 8; key < 0xff; key++) {
        const bool isHeld = input::IsKeyHeld(key);
        if (isHeld == s_WasHeld[key]) {
            continue;
        }
        s_WasHeld[key] = isHeld;
        const int scancode = key == 0xdb ? SDL_SCANCODE_LEFTBRACKET : key == 0xdd ? SDL_SCANCODE_RIGHTBRACKET : paper_cut::GetScancode(key);
        if (!isWanted || (!isEditor && scancode != SDL_SCANCODE_F4) || scancode == SDL_SCANCODE_UNKNOWN) {
            continue;
        }
        SDL_Event event = {};
        event.type = isHeld ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.timestamp = SDL_GetTicksNS();
        event.key.scancode = static_cast<SDL_Scancode>(scancode);
        event.key.mod = static_cast<SDL_Keymod>((isShift ? SDL_KMOD_LSHIFT : 0) | (isControl ? SDL_KMOD_LCTRL : 0));
        event.key.key = SDL_GetKeyFromScancode(event.key.scancode, event.key.mod, false);
        event.key.down = isHeld;
        portSettingsEvent(&event);
    }
}

/** Paper Cut's pages are told what was used last, a controller or the keyboard and the mouse: its keyboard of letters comes for a controller. */
void TellWhatIsUsed(bool isPad) {
    SDL_Event event = {};
    event.type = isPad ? SDL_EVENT_GAMEPAD_AXIS_MOTION : SDL_EVENT_KEY_DOWN;
    event.gaxis.value = isPad ? SDL_JOYSTICK_AXIS_MAX : 0;
    portMenuUiEvent(&event);
}

/** While that keyboard is up, the controller's buttons are its own (port/pad_keyboard.h). */
void PressLetters(u32 fresh) {
    const struct {
        u32 button;
        int to;
    } LETTER_BUTTONS[] = {{hid::PAD_A, portMenuRoleButton(PORT_MENU_CONFIRM, 0)},
                          {hid::PAD_B, portMenuRoleButton(PORT_MENU_BACK, 0)},
                          {hid::PAD_Y, portMenuRoleButton(PORT_MENU_THIRD, 0)},
                          {hid::PAD_X, SDL_GAMEPAD_BUTTON_NORTH},
                          {hid::PAD_L, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
                          {hid::PAD_R, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
                          {hid::PAD_STICK_L, SDL_GAMEPAD_BUTTON_LEFT_STICK},
                          {hid::PAD_PLUS | hid::PAD_START, SDL_GAMEPAD_BUTTON_START}};
    for (const auto& button : LETTER_BUTTONS) {
        if ((fresh & button.button) != 0) {
            SDL_Event event = {};
            event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            event.gbutton.which = portMenuPadId();
            event.gbutton.button = static_cast<Uint8>(button.to);
            event.gbutton.down = true;
            portPadKeyboardEvent(&event);
        }
    }
}

int s_NoteFrames = 0;
const int NOTE_IS_UP = 3;  // it lands within a frame or two

/** B and Escape: out of the page, unless something in it is open or has the keyboard. */
void GoBack() {
    if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && !ImGui::GetIO().WantTextInput) {
        portSettingsPageBack();
    }
}

}  // namespace

namespace pce {
namespace paper_cut {

void FeedPage() {
    static bool s_WasIn = false;
    static u32 s_Held = 0;
    ImGuiIO& io = ImGui::GetIO();
    SendEditorKeys();
    const bool isEditing = IsEditing();
    const bool isIn = HasControls() || isEditing;
    if (!isIn) {
        if (s_WasIn) {
            io.ClearInputKeys();
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            io.AddMouseButtonEvent(0, false);
            io.AddMouseButtonEvent(1, false);
            s_WasIn = false;
            input::WantTyping(false);
        }
        return;
    }
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    const tools::Pad pad = tools::ReadPlayersPad();
    if (!s_WasIn) {
        s_WasIn = true;
        s_Held = pad.hold;  // what opened the page isn't pressed in it, too
        input::TakeMouse();
        input::ClearTouchPointers();
        input::TakeTypedText();
    }
    const u32 fresh = pad.hold & ~s_Held;
    s_Held &= pad.hold;  // (still down since before)
    const u32 seen = pad.hold & ~s_Held;
    if (fresh != 0) {
        TellWhatIsUsed(true);
    }
    const bool hasLetters = portPadKeyboardShown() != 0;
    if (hasLetters) {
        PressLetters(fresh);
    } else if (!isEditing) {  // (the editor says itself when the controller is its panel's)
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;  // (the letters' keyboard took it away)
    }
    for (const auto& button : BUTTONS) {
        io.AddKeyEvent(button.key, !hasLetters && (seen & button.button) != 0);
    }
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, pad.sticks[0] < -0.5f, std::max(0.0f, -pad.sticks[0]));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, pad.sticks[0] > 0.5f, std::max(0.0f, pad.sticks[0]));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, pad.sticks[1] > 0.5f, std::max(0.0f, pad.sticks[1]));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, pad.sticks[1] < -0.5f, std::max(0.0f, -pad.sticks[1]));

    const input::Mouse mouse = input::TakeMouse();
    if (mouse.clicks[input::Mouse_Left] > 0 || IsAnyKeyDown()) {
        TellWhatIsUsed(false);
    }
    if (mouse.isOverPicture && (mouse.hasMoved || mouse.clicks[input::Mouse_Left] > 0)) {
        io.AddMousePosEvent((mouse.x + 1.0f) * 0.5f * hud::WIDTH, (1.0f - mouse.y) * 0.5f * hud::HEIGHT);
    }
    static bool s_IsMouseDown = false;
    if (mouse.clicks[input::Mouse_Left] > 0) {
        io.AddMouseButtonEvent(0, true);
        s_IsMouseDown = true;
    } else if (s_IsMouseDown && !input::IsKeyHeld(MOUSE_LEFT)) {
        // (the host tells of presses only; whether the button is still down is asked as for a key)
        io.AddMouseButtonEvent(0, false);
        s_IsMouseDown = false;
    }
    static bool s_IsRightDown = false;
    if (isEditing && mouse.clicks[input::Mouse_Right] > 0) {
        io.AddMouseButtonEvent(1, true);
        s_IsRightDown = true;
    } else if (s_IsRightDown && !input::IsKeyHeld(MOUSE_RIGHT)) {
        io.AddMouseButtonEvent(1, false);
        s_IsRightDown = false;
    }
    if (isEditing && mouse.isOverPicture && mouse.hasMoved) {
        // So that it follows the pointer again after a controller or a finger. It takes a movement of more than two points for one.
        SDL_Event event = {};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.timestamp = SDL_GetTicksNS();
        event.motion.x = (mouse.x + 1.0f) * 0.5f * hud::WIDTH;
        event.motion.y = (1.0f - mouse.y) * 0.5f * hud::HEIGHT;
        event.motion.xrel = 3.0f;
        portSettingsEvent(&event);
    }
    if (mouse.wheel != 0) {
        io.AddMouseWheelEvent(0.0f, static_cast<float>(mouse.wheel));
    }
    // A finger as Paper Cut has it on its pages: a tap, a drag that scrolls, a hold.
    input::TouchPointerEvent touch;
    while (input::TakeTouchPointer(&touch)) {
        SDL_Event event = {};
        event.type = touch.type == input::TouchPointerEvent::Down   ? SDL_EVENT_FINGER_DOWN
                     : touch.type == input::TouchPointerEvent::Move ? SDL_EVENT_FINGER_MOTION
                     : touch.type == input::TouchPointerEvent::Up   ? SDL_EVENT_FINGER_UP
                                                                    : SDL_EVENT_FINGER_CANCELED;
        event.tfinger.fingerID = 1;
        event.tfinger.x = touch.x;
        event.tfinger.y = touch.y;
        if (!isEditing) {  // (the editor has the fingers from touch_game.cpp)
            portTouchMouseEvent(&event);
        }
    }

    io.AddKeyEvent(ImGuiMod_Shift, input::IsKeyHeld(KEY_SHIFT));
    io.AddKeyEvent(ImGuiMod_Ctrl, input::IsKeyHeld(KEY_CONTROL));
    // Paper Cut's pages keep the face buttons from Dear ImGui and take confirm and back as these two keys (portMenuUiFrame).
    const u32 presses = hasLetters ? 0 : seen;
    for (const auto& key : KEYS) {
        const u32 button = key.to == ImGuiKey_Space ? hid::PAD_A : key.to == ImGuiKey_Escape ? hid::PAD_B : 0;
        io.AddKeyEvent(key.to, input::IsKeyHeld(key.key) || (presses & button) != 0);
    }
    std::string typed;
    for (const char letter : input::TakeTypedText()) {
        if (letter != '\b' && letter != '\n') {
            typed += letter;
            continue;
        }
        // (from a phone's keyboard: pce/typing.h)
        const ImGuiKey key = letter == '\b' ? ImGuiKey_Backspace : ImGuiKey_Enter;
        io.AddInputCharactersUTF8(typed.c_str());
        io.AddKeyEvent(key, true);
        io.AddKeyEvent(key, false);
        typed.clear();
    }
    io.AddInputCharactersUTF8(typed.c_str());
    const ImGuiPlatformImeData& line = ImGui::GetCurrentContext()->PlatformImeData;
    input::WantTyping(io.WantTextInput && !hasLetters, line.InputPos.y / hud::HEIGHT, line.InputLineHeight / hud::HEIGHT);

    static bool s_WasEscape = true;
    const bool isEscape = input::IsKeyHeld(0x1b);
    if (!isEditing && ((fresh & hid::PAD_B) != 0 || (isEscape && !s_WasEscape))) {
        GoBack();
    }
    s_WasEscape = isEscape;
}

void DrawPage() {
    CountPicture();
    portSettingsDraw();
    portPadKeyboardDraw();
    // A note over the game has its first button chosen, but Dear ImGui neither shows the choice nor lets A press it before the
    // controller has moved it once.
    s_NoteFrames = portSettingsBoxUp() != 0 && portSettingsIsOpen() == 0 ? s_NoteFrames + 1 : 0;
    if (s_NoteFrames == NOTE_IS_UP) {
        ImGui::SetNavCursorVisible(true);
    }
    // The mouse and the fingers that are on no control are the page's meanwhile. Said once when it closes, not in every frame: the
    // Start menu's pages say it too (settings_tab.cpp, features/pause_tabs).
    static bool s_HasFingers = false;
    const bool hasFingers = portSettingsIsOpen() != 0 || HasResultsUp() || IsEditing();
    if (hasFingers || s_HasFingers) {
        input::SetOverlayMenuOpen(hasFingers);
    }
    s_HasFingers = hasFingers;
}

}  // namespace paper_cut
}  // namespace pce

// F1 and the touch controls' menu button: the settings in the game's own menu. The full page is only opened by its own row there.
static pce::features::EachFrame s_Frame([] {
    if (pce::input::TakeOverlayMenuOpenRequest() >= 0) {
        portSettingsIsOpen() != 0 ? portSettingsToggle() : pce_TogglePaperCutSettings();
    }
});

static pce::features::OnButton s_Button("paper_cut.settings", [] {
    pce::features::CloseAllPages();
    pce_OpenFullSettingsPage(nullptr);
});

extern "C" {

void PADBlockInput(bool block) { s_IsBlocked = block; }

void PADSetKeyboardActive(u32, BOOL active) { s_IsTyping = active == 0; }

float aurora_get_fps(void) { return s_Rate; }

// The action commands' cue on the full page's own layer (port/src/common/ac_cue_pc.c). What the battle asks for is
// put here by features/battle_cues.
int gPortAcCueState, gPortAcCueLead, gPortAcZone, gPortAcCueShape, gPortAcCueOnGameA;
unsigned gPortAcZoneAt, gPortAcCueBattle;
int portAcCueIcon(int) { return 0; }

// --- The states of this run (features/save_states) ---

int portSaveStateSupported(void) { return 1; }
const char* portSaveStateInfo(int slot) { return pce::states::GetSlotInfo(slot); }
void portSaveStateRequest(int slot, int load) { load != 0 ? pce::states::RequestLoad(slot) : pce::states::RequestSave(slot); }
// (the notice of a save or a load is the states' own)
const char* portSaveStateStatus(void) { return nullptr; }
const char* portSaveStateStatusEnglish(void) { return nullptr; }
const char* portSaveStateLabel(int slot) { return pce::states::GetSlotLabel(slot); }
void portSaveStateSetLabel(int slot, const char* label) { pce::states::SetSlotLabel(slot, label != nullptr ? label : ""); }

// (portWarpRequestSave is in features/import_saves/save_warps.cpp; this game resumes from the title by itself, features/quick_resume)
void portWarpRequestContinue(const char*, int) {}
int portWarpAsking(int*) { return 0; }
void portWarpAnswer(int) {}
void portResumeFlush(void) { pce::quick_resume::KeepNow(); }
// Missing: from any thread, with no memory left, this game's save can't be made. The last kept place stays.
void portResumeLastWords(void) {}

// The remake is always wide.
int portWidescreenWide(void) { return 1; }

// Paper Cut's scripted tests only.
void portFlowsRowAway(int) {}

// The host minds the window's focus itself, and there is no copy of the settings in a cloud.
void portSettingsFocus(int) {}
void portSettingsCloudTick(void) {}

}  // extern "C"

// Missing: the flight recorder (its file is Aurora's; see launcher_quiet.cpp).
void portFlightRecordButtons() {}
