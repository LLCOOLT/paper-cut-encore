// The on-screen controls are Paper Cut's (settings/touch_overlay.cpp). Here is what they ask of this game (port/touch_game.h):
// the Switch's buttons and how they reach the game, the pages that want the fingers beside them, and the sheet over the whole
// window that they are drawn on.
#include "touch_game.h"

#include <SDL3/SDL_events.h>
#include <dolphin/pad.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <thread>
#include <utility>
#include <vector>

#include "comfort_setting.h"
#include "controllers_menu.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "imgui_layer.h"
#include "launcher_style.h"
#include "menu_mouse/menu_mouse.h"
#include "page_host.h"
#include "pce/input.h"
#include "pce/touch.h"
#include "photo_mode/photo_mode.h"
#include "port/gameplus.h"
#include "port/large_text.h"
#include "port/menu_tap.h"
#include "port/pou.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/touch_game.h"
#include "port/touch_overlay.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "runs_results.h"
#include "setting_window.h"
#include "touch/touch.h"
#include "touch_screen.h"
#include "ui/manager.h"

extern "C" void PADBlockInput(bool block);
extern "C" void portSettingsEvent(const void* sdlEvent);  // settings_ui.cpp
int portMapEditorState();  // map_editor.cpp: 1 it has the controls, 2 its test play, 0 it isn't open

namespace {

using namespace pce;
typedef std::chrono::steady_clock Clock;

// The game's buttons that a GameCube controller hasn't, as bits beside PAD_*'s.
const unsigned BIT_ZL = 1u << 28, BIT_ZR = 1u << 29, BIT_MINUS = 1u << 30, BIT_STICK = 1u << 26, BIT_RIGHT_STICK = 1u << 27;

const struct {
    unsigned from;
    uint32_t to;
} BUTTONS[] = {
    {PAD_BUTTON_A, input::Button_A},         {PAD_BUTTON_B, input::Button_B},        {PAD_BUTTON_X, input::Button_X},
    {PAD_BUTTON_Y, input::Button_Y},         {PAD_TRIGGER_L, input::Button_L},       {PAD_TRIGGER_R, input::Button_R},
    {BIT_ZL, input::Button_ZL},              {BIT_ZR, input::Button_ZR},             {PAD_BUTTON_START, input::Button_Plus},
    {BIT_MINUS, input::Button_Minus},        {BIT_STICK, input::Button_StickL},      {BIT_RIGHT_STICK, input::Button_StickR},
    {PAD_BUTTON_LEFT, input::Button_Left},   {PAD_BUTTON_RIGHT, input::Button_Right}, {PAD_BUTTON_UP, input::Button_Up},
    {PAD_BUTTON_DOWN, input::Button_Down},
};

bool IsOn() { return pce_GetOption("touch.show") != touch::SHOW_NEVER; }

/** What of the picture a finger that the game is told of is on now, 0 to 1. */
struct Point {
    float x = 0.0f, y = 0.0f;
};

void Tell(input::TouchPointerEvent::Type type, Point at) {
    input::TouchPointerEvent event;
    event.type = type;
    event.x = at.x;
    event.y = at.y;
    input::PushTouchPointer(event);
}

// ---------------------------------------------------------------------------------------------------------------------
// The buttons
// ---------------------------------------------------------------------------------------------------------------------

input::TouchState s_Held;  // what the controls hold

// The ring of partners, turned by the finger that holds its button: a step for each part of the way.
const float WHEEL_STEP = 90.0f;  // on the hud
int s_WheelFrames = 0;           // for so long the ring counts as open
bool s_HasWheelPlace = false;
float s_WheelX = 0.0f;
int s_WheelSteps = 0;  // still to go, right is positive
int s_StepReadings = 0;  // left of a step: two with its button down, two with it up, as the ring misses shorter ones
uint32_t s_StepButton = 0;

/** What the game is told in this frame. */
void SendState() {
    input::TouchState state = s_Held;
    if (gPortQuickSwapTouch != 0) {
        state.buttons |= input::Button_L;  // the game's own ring; let go at once, the next partner (features/partner_wheel)
    } else {
        s_HasWheelPlace = false;
        s_WheelSteps = 0;
    }
    if (s_StepReadings == 0 && s_WheelSteps != 0) {
        s_StepButton = s_WheelSteps > 0 ? input::Button_Right : input::Button_Left;
        s_WheelSteps += s_WheelSteps > 0 ? -1 : 1;
        s_StepReadings = 4;
    }
    if (s_StepReadings > 0) {
        state.buttons |= s_StepReadings > 2 ? s_StepButton : 0;
        s_StepReadings--;
    }
    input::SetTouchState(state);
}

// ---------------------------------------------------------------------------------------------------------------------
// The fingers
// ---------------------------------------------------------------------------------------------------------------------

bool s_IsNewFrame = true;
Clock::time_point s_LastRead;
std::thread::id s_GameThread;
std::deque<input::TouchFinger> s_Waiting;  // an end that has to wait for the next frame, and what came after it
bool s_WasOn = false;

struct Tap {
    Point at;
    Clock::time_point when;
    bool isThere = false;
};
Tap s_Tap;

void NoteTap(float nx, float ny) { s_Tap = {{nx, ny}, Clock::now(), true}; }

// A tap on what goes along with a finger: it only counts once the finger is lifted without having moved it.
Point s_HeldTap;
bool s_IsTapHeld = false;

void EndHeldTap(bool isLifted) {
    if (s_IsTapHeld && isLifted && !paper_cut::HasScrolled()) {
        NoteTap(s_HeldTap.x, s_HeldTap.y);
        portMenuClick(s_HeldTap.x, s_HeldTap.y);
    }
    s_IsTapHeld = false;
}

SDL_Event MakeEvent(const input::TouchFinger& finger) {
    SDL_Event event = {};
    switch (finger.kind) {
    case input::TouchFinger::Down: event.type = SDL_EVENT_FINGER_DOWN; break;
    case input::TouchFinger::Move: event.type = SDL_EVENT_FINGER_MOTION; break;
    case input::TouchFinger::Up: event.type = SDL_EVENT_FINGER_UP; break;
    case input::TouchFinger::Lost: event.type = SDL_EVENT_FINGER_CANCELED; break;
    case input::TouchFinger::AllLost: event.type = SDL_EVENT_WINDOW_FOCUS_LOST; return event;
    }
    event.tfinger.fingerID = finger.id;
    event.tfinger.x = finger.x;
    event.tfinger.y = finger.y;
    return event;
}

/** Where the finger is in the game's picture, from 0 to 1. */
Point GetInPicture(const input::TouchFinger& finger) {
    paper_cut::TouchScreen screen;
    if (!paper_cut::GetTouchScreen(&screen)) {
        return {finger.x, finger.y};  // a test without a window: the picture is all there is
    }
    const PortLayout& area = screen.layout;
    return {(finger.x * static_cast<float>(screen.width) - area.picX) / area.picW, (finger.y * static_cast<float>(screen.height) - area.picY) / area.picH};
}

/** The map editor takes the fingers as they are: one places and looks, two fly. In its test play it only wants to know of a tap on its sign. */
bool FeelEditor(const input::TouchFinger& finger) {
    const int state = portMapEditorState();
    if (state == 0) {
        return false;
    }
    if (state == 1 || finger.kind == input::TouchFinger::Down) {
        SDL_Event event = MakeEvent(finger);
        if (finger.kind != input::TouchFinger::AllLost) {
            const Point at = GetInPicture(finger);
            event.tfinger.x = at.x;
            event.tfinger.y = at.y;
        }
        portSettingsEvent(&event);
    }
    return state == 1;
}

/** Without the controls one finger is a pointer for the pages and the menus. */
void FeelPlain(const input::TouchFinger& finger) {
    static uint64_t s_Id = 0;
    static bool s_IsDown = false, s_IsPages = false;
    static Point s_At;
    if (finger.kind == input::TouchFinger::Down ? s_IsDown : !s_IsDown || (finger.kind != input::TouchFinger::AllLost && finger.id != s_Id)) {
        return;
    }
    if (finger.kind != input::TouchFinger::AllLost) {  // (that has no place)
        s_At = GetInPicture(finger);
    }
    switch (finger.kind) {
    case input::TouchFinger::Down:
        s_IsDown = true;
        s_Id = finger.id;
        s_IsPages = porttouch::pageUp();
        if (s_IsPages) {
            Tell(input::TouchPointerEvent::Down, s_At);
        } else if (portMenuOpen() != 0 || portMenuTapInZone(s_At.x, s_At.y) != 0) {
            portMenuTap(s_At.x, s_At.y);
        }
        break;
    case input::TouchFinger::Move:
        if (s_IsPages) {
            Tell(input::TouchPointerEvent::Move, s_At);
        } else if (portMenuOpen() != 0) {
            portMenuDrag(s_At.x, s_At.y);
        }
        break;
    default:
        s_IsDown = false;
        if (s_IsPages) {
            Tell(finger.kind == input::TouchFinger::Up ? input::TouchPointerEvent::Up : input::TouchPointerEvent::Lost, s_At);
        }
        break;
    }
}

void ReadFingers() {
    if (std::this_thread::get_id() != s_GameThread) {
        return;
    }
    // (the game may read its controller several times in a frame, and in a loop without frames)
    const Clock::time_point now = Clock::now();
    if (!s_IsNewFrame && now - s_LastRead < std::chrono::milliseconds(30)) {
        return;
    }
    s_IsNewFrame = false;
    s_LastRead = now;
    if (s_WheelFrames > 0) {
        s_WheelFrames--;
    }
    gPortPartnerWheelOpen = s_WheelFrames > 0 ? 1 : 0;
    for (input::TouchFinger finger; input::TakeTouchFinger(&finger);) {
        s_Waiting.push_back(finger);
    }
    const bool isOn = IsOn();
    if (!s_Waiting.empty() || isOn != s_WasOn) {
        paper_cut::WithImGui([&] {
            if (s_WasOn && !isOn) {
                portTouchReleaseAll();
                s_Held = input::TouchState();
            }
            // A tap shorter than two frames is held for as long: some of the game's screens miss one of a single frame.
            static std::vector<std::pair<uint64_t, uint32_t>> s_Fresh;  // the fingers that came down, and in which reading
            static uint32_t s_Reading = 0;
            s_Reading++;
            s_Fresh.erase(std::remove_if(s_Fresh.begin(), s_Fresh.end(), [](const auto& down) { return s_Reading - down.second >= 2; }), s_Fresh.end());
            while (!s_Waiting.empty()) {
                const input::TouchFinger finger = s_Waiting.front();
                if (finger.kind == input::TouchFinger::Up &&
                    std::any_of(s_Fresh.begin(), s_Fresh.end(), [&finger](const auto& down) { return down.first == finger.id; })) {
                    break;
                }
                s_Waiting.pop_front();
                if (finger.kind == input::TouchFinger::Down) {
                    s_Fresh.push_back({finger.id, s_Reading});
                }
                if (FeelEditor(finger)) {
                    // (it was the editor's)
                } else if (isOn) {
                    const SDL_Event event = MakeEvent(finger);
                    portTouchEvent(&event);
                } else {
                    FeelPlain(finger);
                }
                if (finger.kind != input::TouchFinger::Down && finger.kind != input::TouchFinger::Move) {
                    EndHeldTap(finger.kind == input::TouchFinger::Up);
                }
            }
        });
    }
    if (isOn || s_WasOn) {
        SendState();
    }
    s_WasOn = isOn;
}

// ---------------------------------------------------------------------------------------------------------------------
// The drawing
// ---------------------------------------------------------------------------------------------------------------------

const float LONGEST_SIDE = 1920.0f;  // of the sheet, in pixels: a finer screen's is stretched

ImDrawList* s_List = nullptr;

/**
 * "Joy-Con colours": the GameCube controller's, by which each control is known, become those of a pair of Joy-Con: neon blue on the
 * left half of the screen, neon red on the right one, and pale face buttons. The signs stay as they are.
 */
void PaintAsJoyCon(ImDrawList* list, float middle) {
    static const paper_cut::Setting s_IsJoyCon("touch_joycon"), s_HasColours("touch_colours");
    if (s_IsJoyCon.Get() == 0 || s_HasColours.Get() == 0) {
        return;
    }
    // (extern/paper_cut/settings/touch_overlay.cpp, tint)
    static const ImU32 BODY[] = {IM_COL32(206, 208, 220, 0), IM_COL32(132, 104, 240, 0), IM_COL32(255, 206, 30, 0)};
    static const ImU32 FACES[] = {IM_COL32(40, 200, 150, 0), IM_COL32(236, 66, 66, 0), IM_COL32(226, 226, 234, 0)};
    const ImU32 noAlpha = ~IM_COL32_A_MASK, blue = IM_COL32(10, 185, 230, 0), red = IM_COL32(255, 60, 40, 0), pale = IM_COL32(236, 238, 242, 0);
    for (ImDrawVert& corner : list->VtxBuffer) {
        const ImU32 color = corner.col & noAlpha, alpha = corner.col & IM_COL32_A_MASK;
        if (std::find(std::begin(BODY), std::end(BODY), color) != std::end(BODY)) {
            corner.col = (corner.pos.x < middle ? blue : red) | alpha;
        } else if (std::find(std::begin(FACES), std::end(FACES), color) != std::end(FACES)) {
            corner.col = pale | alpha;
        }
    }
}

void Draw() {
    paper_cut::TouchScreen screen;
    if (!IsOn() || !paper_cut::GetTouchScreen(&screen)) {
        paper_cut::PaintOnWindow(nullptr, 0, 0, 1.0f);
        return;
    }
    if (s_List == nullptr) {
        s_List = new ImDrawList(ImGui::GetDrawListSharedData());
    }
    const float width = static_cast<float>(screen.width), height = static_cast<float>(screen.height);
    const float scale = std::min(screen.pixels, LONGEST_SIDE / std::max(width, height));
    s_List->_ResetForNewFrame();
    s_List->Flags = ImDrawListFlags_AntiAliasedLines | ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AllowVtxOffset;
    s_List->_FringeScale = 1.0f / scale;
    s_List->PushTextureID(ImGui::GetIO().Fonts->TexID);
    s_List->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(width, height));
    ImGui::PushFont(gLauncherFonts.body != nullptr ? gLauncherFonts.body : ImGui::GetFont());
    portTouchDraw();
    ImGui::PopFont();
    PaintAsJoyCon(s_List, width * 0.5f);
    paper_cut::PaintOnWindow(s_List, static_cast<int>(std::lround(width * scale)), static_cast<int>(std::lround(height * scale)), scale);
}

hud::Updater s_Updater([] { s_IsNewFrame = true; });

const bool s_IsSet = [] {
    paper_cut::SetWindowDraw(Draw);
    portSettingsDeclare("touch_joycon", 0, 0, 1);
    portSettingsAddToggle("Controls", "Joy-Con colours",
                          "The on-screen controls in the colours of a pair of Joy-Con: neon blue on the left, neon red on the right. In place of "
                          "GameCube colours, while those are on.",
                          0, "touch_joycon", "touch on-screen colors colours style joy-con switch neon");
    // Its place is with the GameCube's colours, under that row; a search and the Start menu still have it by itself.
    portSettingsSetBelow("touch_colours", [](int) {
        static const paper_cut::Setting s_IsJoyCon("touch_joycon");
        bool isOn = s_IsJoyCon.Get() != 0;
        if (ImGui::Checkbox(portTr("Joy-Con colours"), &isOn)) {
            s_IsJoyCon.Set(isOn ? 1 : 0);
        }
    });
    portSettingsSetCovered("Joy-Con colours", "GameCube colours");
    input::SetTouchReader(ReadFingers);
    return true;
}();

}  // namespace

namespace pce {
namespace paper_cut {

void UpdateTouch() {
    s_GameThread = std::this_thread::get_id();
    PlacePicture(IsOn());
}

bool AreTouchControlsShown() {
    float disc[3];
    return IsOn() && portTouchDiscs(disc, 1) > 0;
}

bool TakeTapIn(float left, float top, float width, float height) {
    const float x = s_Tap.at.x * hud::WIDTH, y = s_Tap.at.y * hud::HEIGHT;
    if (!s_Tap.isThere || Clock::now() - s_Tap.when > std::chrono::milliseconds(200) || x < left || x >= left + width || y < top || y >= top + height) {
        return false;
    }
    s_Tap.isThere = false;
    return true;
}

}  // namespace paper_cut
}  // namespace pce

/** The row that opens the layout editor, on Paper Cut's page and in the Start menu, which lists sections alone. */
static const bool s_HasMoveRow = [] {
    portSettingsAddSection(
        "Controls", "Move the on-screen controls",
        "Over the paused game: drag them where you like (each cluster moves together), tap one for its size, opacity or to hide "
        "it, or pick a preset; then Done. Held upright and sideways each keep their own. Holding the on-screen menu button "
        "opens this too.",
        PORT_SETTING_IN_GAME,
        [](int inGame) {
            if (inGame != 0 && ImGui::Button(portTr("Move the on-screen controls"))) {
                portSettingsToggle();
                portTouchEditRequest();
            }
        },
        "touch layout position");
    return true;
}();

void pce_TouchWheelFrame() { s_WheelFrames = 3; }

namespace porttouch {

const Button kButtons[kControlCount] = {
    {true, nullptr, 0, nullptr},  // kStick
    {true, "A", PAD_BUTTON_A, "A, B, X and Y"},
    {true, "B", PAD_BUTTON_B, nullptr},
    {true, "X", PAD_BUTTON_X, nullptr},
    {true, "Y", PAD_BUTTON_Y, nullptr},
    {true, "ZR", BIT_ZR, "ZR"},
    {true, "L", PAD_TRIGGER_L, nullptr},
    {true, "R", PAD_TRIGGER_R, nullptr},
    {true, "+", PAD_BUTTON_START, "+"},
    {true, nullptr, 0, nullptr},  // kFast
    {true, nullptr, 0, nullptr},  // kSwap
    {true, nullptr, 0, nullptr},  // kMenu
    {true, nullptr, 0, "Right stick"},
    {true, nullptr, 0, nullptr},  // kDpad
    {true, nullptr, 0, nullptr},  // kPhoto
    {true, nullptr, 0, nullptr},  // kEdit
    {true, nullptr, 0, nullptr},  // kSpin
    {true, nullptr, 0, nullptr},  // kSprint
    {true, "AUTO", 0, nullptr},
    {true, "ZL", BIT_ZL, "ZL"},
    {true, "-", BIT_MINUS, "-"},
    {true, nullptr, BIT_STICK, "Left stick press"},
    {true, nullptr, BIT_RIGHT_STICK, "Right stick press"},
};

const Facts kFacts = {
    true,
    false,
    "The on-screen controls in the GameCube controller's colours: a green A, a red B, a purple ZL and ZR, a yellow right "
    "stick. Off: all white.",
    "A button beside + that moves and resizes the on-screen controls, over the paused game; tap it again (it says Done "
    "meanwhile) to keep the new layout.",
};

void send(unsigned, const Held& held) {
    const auto tilt = [](float way) { return static_cast<int32_t>(std::clamp(way, -1.0f, 1.0f) * input::STICK_MAX); };
    s_Held = input::TouchState();
    for (const auto& button : BUTTONS) {
        s_Held.buttons |= (held.buttons & button.from) != 0 ? button.to : 0;
    }
    s_Held.leftX = tilt(held.stickX);
    s_Held.leftY = tilt(-held.stickY);
    s_Held.rightX = tilt(held.cX);
    s_Held.rightY = tilt(-held.cY);
}

void sendNothing(unsigned) { s_Held = input::TouchState(); }

bool windowSize(int* w, int* h) {
    paper_cut::TouchScreen screen;
    const bool isKnown = paper_cut::GetTouchScreen(&screen);
    *w = screen.width;
    *h = screen.height;
    return isKnown;
}

bool layout(PortLayout* out) {
    paper_cut::TouchScreen screen;
    const bool isKnown = paper_cut::GetTouchScreen(&screen);
    *out = screen.layout;
    return isKnown;
}

float pointsPerMm() {
    paper_cut::TouchScreen screen;
    return paper_cut::GetTouchScreen(&screen) ? screen.pointsPerMm : 0.0f;
}

float unit() {
    paper_cut::TouchScreen screen;
    return paper_cut::GetTouchScreen(&screen) ? screen.unit : 0.0f;
}

float textPx(float px) {
    // The usual 13 are to be 2.3 millimetres high on a phone, and never smaller than on a computer.
    const float USUAL = 13.0f, USUAL_MM = 2.3f;
    return px * std::max(1.0f, USUAL_MM * pointsPerMm() / USUAL) * portLargeTextScale();
}

/** Paper Cut's windows over this game are on the hud's layer: the picture, 1920 by 1080. */
void pagePoint(float* x, float* y) {
    PortLayout area;
    if (layout(&area) && area.picW > 0.0f && area.picH > 0.0f) {
        *x = (*x - area.picX) / area.picW * hud::WIDTH;
        *y = (*y - area.picY) / area.picH * hud::HEIGHT;
    }
}

ImDrawList* drawList(bool) { return s_List; }

bool pageUp() {
    return portSettingsIsOpen() != 0 || portSettingsBoxUp() != 0 || paper_cut::HasResultsUp() || input::IsOverlayMenuOpen() || input::AreTouchPointersWanted();
}

void pagePointer(int kind, float nx, float ny) {
    static Point s_At;  // (a finger that is gone has no place)
    s_At = kind != 3 ? Point{nx, ny} : s_At;
    static const input::TouchPointerEvent::Type s_Types[] = {input::TouchPointerEvent::Down, input::TouchPointerEvent::Move, input::TouchPointerEvent::Up,
                                                             input::TouchPointerEvent::Lost};
    Tell(s_Types[kind & 3], s_At);
}

void menuFingerUp(bool) {}

bool otherInputUsed() { return input::TakeOtherInputUsed(); }

bool startsHidden() { return pce_GetOption("touch.show") == touch::SHOW_WHEN_TOUCHED; }

/** The host tells of each finger's end, and of the window's when it goes: none is lost without a word. */
bool fingerLost(unsigned long long, unsigned long long) { return false; }

void holdUnderEditor(bool isOn) {
    if (portStateSyncOn() == 0) {
        photo_mode::HoldGame(isOn);  // (it goes on being drawn, so that the controls are seen as they move)
    }
    PADBlockInput(isOn);
}

bool swapOffered() {
    if (!features::IsInGame() || hud::IsInBattle() || (portGameplus("quick_swap") == 0 && portGameplus("partner_wheel") == 0) || pouch::g_PouchData == nullptr) {
        return false;
    }
    int count = 0;
    for (int i = pouch::PARTY_CHRISTINE; i <= pouch::PARTY_CHUCHULINA; i++) {
        const pouch::PouchParty& member = pouch::g_PouchData->party[i];
        count += member.joined && !member.away ? 1 : 0;
    }
    return count > 1;
}

/**
 * A phone held sideways has the picture nearly as high as itself, and a notch leaves some three millimetres beside it. So
 * the controls keep to its edges and bottom corners: the thumbs' ones below, above them two narrow columns with the rest,
 * as they lie on a controller (minus on the left, plus on the right). The middle stays free for the menus' rows, their help
 * and the battle's commands. All else (a tablet, a phone held upright) has the shared places.
 */
bool ownSpots(const PortLayout& area, float u, Spot spots[kControlCount]) {
    if (area.portrait != 0 || !paper_cut::IsPhone()) {
        return false;
    }
    const float left = area.ctrlX, right = area.ctrlX + area.ctrlW, bottom = area.ctrlY + area.ctrlH;
    // from the left edge (or, less than 0, from the right one) and up from the bottom, in size units
    const auto put = [&](Control c, float x, float y, float r, float wide = 0.0f, float high = 0.0f) {
        spots[c] = {(x < 0.0f ? right : left) + x * u, bottom - y * u, r * u, wide, high};
    };
    const float SMALL = 0.042f;  // a column's round buttons; a finger's reach around them is larger (the shared hitTest)
    put(kStick, 0.177f, 0.177f, 0.16f);
    put(kDpad, 0.447f, 0.102f, 0.09f);
    put(kZL, 0.077f, 0.388f, 0.05f, 1.3f, 0.84f);
    put(kL, 0.077f, 0.487f, 0.05f, 1.3f, 0.84f);
    put(kMinus, 0.055f, 0.586f, SMALL);
    put(kFast, 0.055f, 0.684f, SMALL);
    put(kPhoto, 0.055f, 0.782f, SMALL);
    put(kAuto, 0.058f, 0.884f, 0.046f);
    put(kStickPress, 0.34f, 0.34f, 0.045f);
    put(kZ, -0.077f, 0.4f, 0.05f, 1.3f, 0.84f);
    put(kR, -0.077f, 0.498f, 0.05f, 1.3f, 0.84f);
    put(kStart, -0.055f, 0.596f, SMALL);
    put(kMenu, -0.055f, 0.694f, SMALL);
    put(kEdit, -0.055f, 0.792f, SMALL);
    put(kCStick, -0.385f, 0.072f, 0.06f);
    put(kSprint, -0.378f, 0.365f, 0.05f);
    put(kSwap, -0.495f, 0.25f, 0.05f);
    put(kSpin, -0.495f, 0.365f, 0.05f);
    put(kCStickPress, -0.505f, 0.07f, 0.045f);
    return true;
}

/** The game has no use for a stick pressed in, and what Paper Cut binds to them has buttons of its own here. */
bool hiddenAtFirst(int portrait, int control) {
    return portrait == 0 && (control == kStickPress || control == kCStickPress) && paper_cut::IsPhone();
}

/** On the field alone: not over a menu, a page, a talk or a battle. */
bool moveHintFits() { return hud::IsFieldFree() && portMenuOpen() == 0 && !pageUp(); }

void postEvent(SDL_Event* event) {
    input::TouchFinger finger;
    switch (event->type) {
    case SDL_EVENT_FINGER_DOWN: finger.kind = input::TouchFinger::Down; break;
    case SDL_EVENT_FINGER_MOTION: finger.kind = input::TouchFinger::Move; break;
    case SDL_EVENT_FINGER_UP: finger.kind = input::TouchFinger::Up; break;
    default: return;
    }
    finger.id = event->tfinger.fingerID;
    finger.x = event->tfinger.x;
    finger.y = event->tfinger.y;
    input::PushTouchFinger(finger);
}

void shot(const char*) {}  // Missing: the tests of this game take their pictures themselves (game/src/encore/pilot_checks.cpp).

}  // namespace porttouch

extern "C" {

int gPortQuickSwapTouch = 0, gPortPartnerWheelOpen = 0;

void portPartnerWheelPointer(float x, float) {
    if (!s_HasWheelPlace || s_WheelFrames == 0) {
        s_HasWheelPlace = true;
        s_WheelX = x;
        return;
    }
    while (std::fabs(x - s_WheelX) >= WHEEL_STEP) {
        const int step = x > s_WheelX ? 1 : -1;
        s_WheelSteps = std::clamp(s_WheelSteps + step, -3, 3);
        s_WheelX += static_cast<float>(step) * WHEEL_STEP;
    }
}

void portMenuTap(float nx, float ny) {
    if (portPouPointerDown(nx * hud::WIDTH, ny * hud::HEIGHT, 1) != 0) {
        return;  // (it opens the options of what it is on)
    }
    paper_cut::BeginDrag();
    if (portMenuOpen() != 0 && paper_cut::IsScrolledByDrag()) {
        s_HeldTap = {nx, ny};
        s_IsTapHeld = true;
        portMenuHover(nx, ny);  // (the cursor goes there at once)
        return;
    }
    NoteTap(nx, ny);
    portMenuClick(nx, ny);
}

/** A list of the game's own, and the screens before the game, which wait for A. */
int portMenuTapInZone(float nx, float ny) { return menu_mouse::IsListUp() || !features::IsInGame() || paper_cut::IsOptionSpot(nx, ny) ? 1 : 0; }
int portMenuKeyInZone(float, float) { return 0; }

/** The game's own keyboard, for a name. */
unsigned portMenuTextEntryPads(void) {
    return ui::g_Manager != nullptr && ui::g_Manager->m_Keyboard != nullptr ? PAD_BUTTON_A | PAD_BUTTON_B | PAD_TRIGGER_L | PAD_TRIGGER_R : 0;
}

// (the controls' buttons are added to the player's after a controller's were changed for the menus, and stay as they are)
void portMenuSetVirtualHeld(int, unsigned) {}

}  // extern "C"
