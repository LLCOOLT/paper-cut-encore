// Hands the window's options to the host, which also keeps them for the next start: the window opens before they are read.
#include "pce/window.h"

#include <math.h>

#include <chrono>
#include <thread>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/settings.h"
#include "online/online.h"
#include "pce/audio.h"
#include "pce/display.h"
#include "wide_picture/wide_picture.h"

void pce_NoteWait();  // features/paper_cut/flight.cpp

using namespace pce::features;
using pce::gfx::WindowMode;

namespace {

/** The options without the mode. */
pce::gfx::WindowSettings GetOptions() {
    pce::gfx::WindowSettings settings;
    settings.screen = pce_GetOption("window.screen");
    settings.isRemembered = pce_GetOption("window.remember") != 0;
    settings.isOnTop = pce_GetOption("window.on_top") != 0;
    return settings;
}

void Apply() {
    static bool s_IsStart = true;
    static s32 s_Option;           // the mode as the option last was
    static WindowMode s_Shown;     // and as the window last was: the player can change either
    static pce::gfx::WindowSettings s_Applied;
    const s32 option = pce_GetOption("window.mode");  // in the order of WindowMode
    const WindowMode shown = pce::gfx::GetWindowMode();
    pce::gfx::WindowSettings settings = GetOptions();
    settings.mode = shown;
    bool isNew = settings.screen != s_Applied.screen || settings.isRemembered != s_Applied.isRemembered || settings.isOnTop != s_Applied.isOnTop;
    if (s_IsStart) {
        // Started in full screen by a launcher: it stays so for this time, and the option as it is.
        s_IsStart = false;
        s_Option = option;
        if (shown == pce::gfx::WINDOW_FRAMED && option != shown) {
            settings.mode = static_cast<WindowMode>(option);
            isNew = true;
        }
    } else if (option != s_Option) {
        s_Option = option;
        settings.mode = static_cast<WindowMode>(option);
        isNew = true;
    } else if (shown != s_Shown) {
        s_Option = shown;
        SetSetting("window.mode", shown);
    }
    if (isNew) {
        pce::gfx::SetWindowSettings(settings);
        s_Applied = settings;
    }
    s_Shown = settings.mode;
}

/** Holds the game and its sounds until the player is back. */
void WaitInBackground() {
    if (pce_GetOption("window.pause") == 0 || pce::gfx::IsWindowInFront() || pce::online::IsTogether()) {
        return;
    }
    pce::audio::SetPaused(true);
    // A window that is closed meanwhile has to let the game save.
    while (!pce::gfx::IsWindowInFront() && !pce::gfx::IsWindowClosing()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        pce_NoteWait();
    }
    pce::audio::SetPaused(false);
}

EachFrame s_Frame([] {
    Apply();
    WaitInBackground();
});

/** The picture's width for its height: 16:9 and what the shape of the picture adds. */
f32 GetAspect() { return 16.0f / 9.0f * wide_picture::GetWidth() / wide_picture::GetHeight(); }

std::u16string ToText(s32 number) {
    const std::string text = std::to_string(number);
    return std::u16string(text.begin(), text.end());
}

OnButton s_Size("window.size", [] {
    Page page;
    page.text = [] { return GetText("WINDOW_SIZE_PAGE"); };
    page.rows = [] {
        std::vector<Page::Row> rows;
        for (s32 height : {540, 720, 900, 1080, 1440, 2160}) {
            const s32 width = static_cast<s32>(roundf(static_cast<f32>(height) * GetAspect()));
            rows.push_back({ToText(width) + u" x " + ToText(height), [width, height] { pce::gfx::ResizeWindow(width, height); }});
        }
        rows.push_back({GetText("WINDOW_SIZE_FIT"), [] {
                            int width, height;
                            if (pce::gfx::GetWindowSize(&width, &height)) {
                                pce::gfx::ResizeWindow(static_cast<int>(roundf(static_cast<f32>(height) * GetAspect())), height);
                            }
                        }});
        return rows;
    };
    OpenPage(page);
});

OnButton s_Center("window.center", [] { pce::gfx::CenterWindow(); });

}  // namespace
