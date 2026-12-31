// The second screen's picture and its settings (companion.h), as Paper Cut's code asks for them (port/companion.h, port/companion_menu.h). Who
// shows it is the presenter's matter: Android's is Paper Cut's own (TtydCompanion.java, companion_android.cpp).
//
// Paper Cut runs the Start menu a second time for that screen, while the game goes on. This game's menu exists once and stops the
// field, so it moves: what is opened there, or with the choice "Menu" by the Start button, is shown there, and the first screen keeps the
// field without it (features/stereo_3d draws both). As long as no menu is up, that screen has the page of companion_page.cpp.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mutex>
#include <string>
#include <vector>

#include "bindings/bindings.h"
#include "companion.h"
#include "framework/kit.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "pce/finish.h"
#include "pce/mouse.h"
#include "port/companion.h"
#include "port/companion_dash.h"
#include "port/companion_menu.h"
#include "port/labs.h"
#include "port/settings.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"

namespace pce {
namespace companion {
namespace {

using ::ui::hud::g_WinWork;
using ::ui::hud::WIN_OPEN_STEP_CLOSED;

/** For tests, which have no second screen: a file that gets the picture (PPM) each time that it isn't there; "<file>.in" has the touches. */
const char* GetTestFile() {
    static const char* const s_Path = getenv("PCE_SECOND_SCREEN");
    return s_Path != nullptr && s_Path[0] != '\0' ? s_Path : nullptr;
}

volatile int s_IsDual = 0, s_IsActive = 0;
bool s_IsAway = false;  // the menu that is up, or about to be

std::mutex s_Lock;  // of what is below: the presenter has a thread of its own
gfx::Picture s_Picture;
bool s_IsPage = true;  // it is the page, else the Start menu
unsigned s_Serial = 0;
struct Input {
    int button;  // PORT_COMPANION_BUTTON_*, 0: a touch
    int phase;
    f32 x, y;
};
std::vector<Input> s_Inputs;
const size_t MOST_INPUTS = 32;

void Add(const Input& input) {
    std::lock_guard<std::mutex> lock(s_Lock);
    const auto isMove = [](const Input& one) { return one.button == 0 && one.phase == PORT_COMPANION_TOUCH_MOVE; };
    if (isMove(input) && !s_Inputs.empty() && isMove(s_Inputs.back())) {
        s_Inputs.back() = input;  // (of moves in a row the last one)
    } else if (s_Inputs.size() < MOST_INPUTS - (isMove(input) ? 2 : 0)) {
        s_Inputs.push_back(input);
    }
}

void Give(gfx::Picture&& picture, bool isPage) {
    std::lock_guard<std::mutex> lock(s_Lock);
    s_Picture = std::move(picture);
    s_IsPage = isPage;
    s_Serial++;
}

/** The menu's own buttons and the mouse's click, as for the menu on the first screen. */
void SendToMenu(const Input& input) {
    static const u32 BUTTONS[] = {0, hid::PAD_A, hid::PAD_B, hid::PAD_UP, hid::PAD_DOWN, hid::PAD_LEFT, hid::PAD_RIGHT, hid::PAD_L, hid::PAD_R,
                                  hid::PAD_X, hid::PAD_Y, hid::PAD_ZL};
    static f32 s_StepY = 0.0f;
    static bool s_IsDrag = false;
    if (input.button != 0) {
        bindings::Press(BUTTONS[input.button]);
        return;
    }
    input::MouseMoved(input.x * 2.0f - 1.0f, 1.0f - input.y * 2.0f, true);
    if (input.phase == PORT_COMPANION_TOUCH_DOWN) {
        s_StepY = input.y;
        s_IsDrag = false;
        return;
    }
    // A drag goes through the list under it, a row for each of its heights; a lift without one is a click.
    const f32 ROW = 0.07f;
    for (; input.y - s_StepY >= ROW; s_StepY += ROW) {
        input::MouseWheel(1);
        s_IsDrag = true;
    }
    for (; s_StepY - input.y >= ROW; s_StepY -= ROW) {
        input::MouseWheel(-1);
        s_IsDrag = true;
    }
    if (input.phase == PORT_COMPANION_TOUCH_UP && !s_IsDrag) {
        input::MouseClicked(input::Mouse_Left);
    }
}

void TakeInputs() {
    std::vector<Input> inputs;
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        inputs.swap(s_Inputs);
    }
    for (const Input& input : inputs) {
        if (IsMenuAway()) {
            SendToMenu(input);
        } else if (input.button != 0) {
            PressPage(input.button);
        } else if (input.phase == PORT_COMPANION_TOUCH_UP) {
            TouchPage(input.x * PAGE_WIDTH, input.y * PAGE_HEIGHT);
        }
    }
}

void DrawPageAnew(bool isForced) {
    static std::string s_Shown, s_Now;
    hud::Canvas canvas;
    DrawPage(canvas);
    canvas.describe(&s_Now);
    gfx::Picture picture;
    if ((isForced || s_Now != s_Shown) && canvas.draw(&picture, PAGE_WIDTH, PAGE_HEIGHT)) {
        s_Shown.swap(s_Now);
        Give(std::move(picture), true);
    }
}

void RunTest() {
    const std::string path = GetTestFile();
    if (FILE* const file = fopen((path + ".in").c_str(), "r")) {
        char line[80];
        while (fgets(line, sizeof(line), file) != nullptr) {
            Input input = {0, PORT_COMPANION_TOUCH_UP, 0.0f, 0.0f};
            if (sscanf(line, "button %d", &input.button) == 1 && input.button > 0 && input.button <= PORT_COMPANION_BUTTON_Z) {
                portCompanionMenuButton(input.button);
            } else if (sscanf(line, "%f %f", &input.x, &input.y) == 2) {
                portCompanionMenuTap(input.x, input.y);
            }
        }
        fclose(file);
        remove((path + ".in").c_str());
    }
    if (FILE* const old = fopen(path.c_str(), "rb")) {
        fclose(old);
        return;
    }
    std::lock_guard<std::mutex> lock(s_Lock);
    FILE* const file = s_Serial != 0 ? fopen(path.c_str(), "wb") : nullptr;
    if (file == nullptr) {
        return;
    }
    fprintf(file, "P6 %d %d 255\n", s_Picture.width, s_Picture.height);
    for (size_t i = 0; i + 3 < s_Picture.pixels.size(); i += 4) {
        fwrite(&s_Picture.pixels[i], 1, 3, file);
    }
    fclose(file);
}

int s_FramesClosed = 0;  // since the menu was up, or was asked for

features::EachFrame s_Frame([] {
    static bool s_WasAway = false;
    const bool isUp = g_WinWork.openStep != WIN_OPEN_STEP_CLOSED;
    s_FramesClosed = isUp ? 0 : s_FramesClosed + 1;
    if (!IsShowing() || s_FramesClosed > 60) {
        s_IsAway = false;  // (closed again, or it never came)
    }
    if (!IsShowing()) {
        s_WasAway = false;
        return;
    }
    // With the choice "Menu" the Start button's menu opens there too, and takes the controller along (second_screen_controls).
    if (isUp && !s_WasAway && portCompanionDashView() == 0 && portCompanionTouchMode() != 0) {
        s_IsAway = true;
    }
    TakeInputs();
    const bool isAway = IsMenuAway();
    if (isAway) {
        gfx::Picture picture;
        if (gfx::TakeOtherPicture(&picture)) {
            Give(std::move(picture), false);
        }
    } else {
        DrawPageAnew(s_WasAway);
    }
    s_WasAway = isAway;
    if (GetTestFile() != nullptr) {
        RunTest();
    }
});

}  // namespace

bool IsShowing() { return (s_IsActive != 0 || GetTestFile() != nullptr) && portCompanionSetting() != 0; }

bool IsMenuAway() { return s_IsAway && IsShowing() && g_WinWork.openStep != WIN_OPEN_STEP_CLOSED; }

void SetMenuAway(bool isAway) {
    s_IsAway = isAway;
    s_FramesClosed = 0;
}

}  // namespace companion
}  // namespace pce

extern "C" {

// (the choices are kept as Paper Cut keeps them; its page shows their rows on Android alone, where there is a second screen)
int portCompanionSetting(void) {
#if defined(__ANDROID__)
    static const int* const s_Value = portSettingsDeclare("second_screen", 1, 0, 1);
    const int* const addOn = portCompanionAddOn();
    return addOn != nullptr ? *addOn != 0 : *s_Value;
#else
    return pce::companion::GetTestFile() != nullptr;
#endif
}

/** A plugged-in display's choice is one of its own: 0 off, 1 the dashboard, 2 the menu, 3 with buttons. */
int* portCompanionAddOn(void) {
    static int* const s_Value = portSettingsDeclare("second_screen_add_on", 0, 0, 3);
    return pce::companion::s_IsDual == PORT_COMPANION_ADD_ON ? s_Value : nullptr;
}

int portCompanionDashView(void) {
    static const int* const s_Value = portSettingsDeclare("second_screen_view", 0, 0, 1);
    if (const int* const addOn = portCompanionAddOn()) {
        return *addOn <= 1;
    }
    return *s_Value == 0;
}

int portCompanionBlackBackground(void) {
    static const int* const s_Value = portSettingsDeclare("second_screen_bg", 0, 0, 1);
    return *s_Value;
}

int portCompanionTouchMode(void) { return portLabOn("second_screen_controls"); }

int portCompanionButtonsShown(void) {
    static const int* const s_Value = portSettingsDeclare("second_screen_buttons", 0, 0, 1);
    if (const int* const addOn = portCompanionAddOn(); addOn != nullptr && *addOn != 0) {
        return portCompanionTouchMode() == 0 || *addOn == 3;
    }
    return portCompanionTouchMode() == 0 || *s_Value != 0;
}

void portCompanionSetDualScreen(int dual) { pce::companion::s_IsDual = dual; }
int portCompanionDualScreen(void) { return pce::companion::s_IsDual != 0 || pce::companion::GetTestFile() != nullptr; }
void portCompanionSetActive(int active) { pce::companion::s_IsActive = active; }
int portCompanionShowing(void) { return pce::companion::IsShowing(); }

int portCompanionMenuReady(void) {
    std::lock_guard<std::mutex> lock(pce::companion::s_Lock);
    return pce::companion::s_Serial != 0;
}

unsigned portCompanionMenuPictureEx(unsigned char* rgba, int cap, int* width, int* height, int* dash, unsigned* seen) {
    using namespace pce::companion;
    std::lock_guard<std::mutex> lock(s_Lock);
    if (width != nullptr) {
        *width = s_Picture.width;
    }
    if (height != nullptr) {
        *height = s_Picture.height;
    }
    if (dash != nullptr) {
        *dash = s_IsPage;
    }
    if (rgba != nullptr && s_Serial != 0 && s_Serial != *seen && s_Picture.pixels.size() <= static_cast<size_t>(cap)) {
        memcpy(rgba, s_Picture.pixels.data(), s_Picture.pixels.size());
        *seen = s_Serial;
    }
    return s_Serial;
}

unsigned portCompanionMenuPicture(unsigned char* rgba, unsigned* seen) {
    return portCompanionMenuPictureEx(rgba, PORT_COMPANION_PICTURE_MAX_BYTES, nullptr, nullptr, nullptr, seen);
}

void portCompanionMenuButton(int button) {
    if (button > 0 && button <= PORT_COMPANION_BUTTON_Z) {
        pce::companion::Add({button, 0, 0.0f, 0.0f});
    }
}
void portCompanionMenuTap(float nx, float ny) {
    pce::companion::Add({0, PORT_COMPANION_TOUCH_DOWN, nx, ny});
    pce::companion::Add({0, PORT_COMPANION_TOUCH_UP, nx, ny});
}
void portCompanionMenuTouch(int phase, float nx, float ny) { pce::companion::Add({0, phase, nx, ny}); }

}  // extern "C"
