// Graphics > Picture size: draws the world at another size. The game knows three by itself: its own 1600 by 900, that of the
// screen, and 3840 by 2160, at which the menus and the finished picture are as large too. For the last the window's pictures
// have to be made that large at the start; without it they are kept small, and the choice waits for the next start.
// Paper Cut's own rows count in the GameCube's 480 lines and are left out (paper_cut/device_not_here.cpp).
#include <algorithm>

#include "battery_saver/battery_saver.h"
#include "encore/picture_events.h"
#include "framework/kit.h"
#include "gfx/manager.h"
#include "pce/display.h"
#include "port/settings.h"

namespace {

enum { SIZE_GAME, SIZE_540, SIZE_720, SIZE_1080, SIZE_FOUR_K, SIZE_WINDOW, SIZE_1440, SIZE_SIX_K, SIZE_COUNT };  // (kept in the player's file: new ones go last)
const char* const NAMES[] = {"The game's (900 lines)", "540 lines", "720 lines", "1080 lines", "4K (2160 lines)", "The window's", "1440 lines", "6K (3240 lines)"};

int* const s_Choice = portSettingsDeclare("picture_size", SIZE_GAME, SIZE_GAME, SIZE_COUNT - 1);
s32 s_Largest = 1080;  // lines that the window's pictures were made for at the start

[[maybe_unused]] const bool s_IsAdded = [] {
    portSettingsAddChoice("Graphics", "Picture size",
                          "How sharp the picture of the world is. More lines are crisper and work the graphics card harder. "
                          "More lines than the screen has make smoother edges (supersampling). 1440 lines and more are there from "
                          "the next start on.",
                          0, "picture_size", NAMES, SIZE_COUNT, "internal resolution scale supersampling supersample ssaa anti-aliasing downsample sharp 4k 6k 1440 1080 720 540 480p lines");
    return true;
}();

/** The lines of the choices that need larger pictures than the game has room for by itself, 0 for the others. */
s32 GetLines(s32 choice) { return choice == SIZE_1440 ? 1440 : choice == SIZE_FOUR_K ? 2160 : choice == SIZE_SIX_K ? 3240 : 0; }

/** The height of the picture, 0 for the game's own. Not larger than 1080: that is all the room without the large pictures. */
s32 GetWantedHeight() {
    switch (*s_Choice) {
    case SIZE_WINDOW: {
        int width, height;
        if (!pce::gfx::GetWindowSize(&width, &height)) {
            return 0;
        }
        // In steps, so that not every pixel by which a window is dragged makes new pictures. That the game's passes take any
        // size of 16:9 is not proven; it uses six different ones itself.
        const s32 fitting = std::min(static_cast<s32>(height), static_cast<s32>(width) * 9 / 16);
        return std::clamp((fitting + 35) / 36 * 36, 360, 1080);
    }
    case SIZE_540: return 540;
    case SIZE_720: return 720;
    case SIZE_1080: return 1080;
    case SIZE_1440:
    case SIZE_FOUR_K:
    case SIZE_SIX_K: return std::min(GetLines(*s_Choice), s_Largest);
    }
    return 0;
}

s32 s_Height;  // that height, once it has stayed the same for a moment

}  // namespace

void pce_PickLargestPicture(s32* width, s32* height) {
    // Asked before the settings are loaded, so the file itself is looked into, once: every asker has to get the same answer.
    static const s32 s_Lines = GetLines(portSettingsPeek(nullptr, "picture_size", SIZE_GAME));
    if (s_Lines != 0) {
        s_Largest = s_Lines;
        *width = s_Lines * 16 / 9;
        *height = s_Lines;
    }
}

void pce_PickPictureSize(s32* width, s32* height) {
    if (battery_saver::IsSaving()) {
        *width = 960;
        *height = 540;
        return;
    }
    if (s_Height != 0) {
        *width = s_Height * 16 / 9;
        *height = s_Height;
    }
}

static pce::features::EachFrame s_Frame([] {
    const s32 SETTLE = 10;  // frames: the edge of a window is dragged through many sizes
    static s32 s_LastHeight = 0, s_Same = 0;
    const s32 height = GetWantedHeight();
    s_Same = height == s_LastHeight ? s_Same + 1 : 0;
    s_LastHeight = height;
    if (height != s_Height && s_Same >= SETTLE && gfx::g_Manager != nullptr) {
        s_Height = height;
        gfx::g_Manager->startup();  // asks for the size anew; the next frame makes the pictures
    }
});
