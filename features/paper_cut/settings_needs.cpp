// What Paper Cut's settings page (settings/settings_ui.cpp) asks of the program besides its rows: pictures, notices,
// the window's safe part. (The Archipelago tab's connection is Paper Cut's own: archipelago/ttyd_ap.cpp.)
#include <stdio.h>

#include <string>

#include "framework/package.h"
#include "framework/settings.h"
#include "port/bindings.h"
#include "port/layout.h"
#include "port/photo.h"
#include "port/savestate.h"
#include "port/tr.h"
#include "port/your_games.h"
#include "screenshot/screenshot.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"

#include "imgui.h"

// (port/platform.h, which only C can read)
extern "C" {
void portShotRequestUser(void);
int portShotUserPending(void);
const char* portShotStatus(void);
}

using namespace pce;

extern "C" {

// --- Pictures ---

void portShotRequestUser(void) { screenshot::Request(); }
int portShotUserPending(void) { return screenshot::IsPending() ? 1 : 0; }

const char* portShotStatus(void) {
    const int result = screenshot::GetResult();
    return result == 0 ? nullptr : portTr(result > 0 ? "Screenshot saved" : "The screenshot could not be saved");
}

const char* portPhotoFolder(void) {
    static std::string s_Folder;
    s_Folder = tools::GetUserPath("photos");
    return s_Folder.c_str();
}
// (this game's pictures were never kept elsewhere)
const char* portPhotoOldFolder(void) { return ""; }

// --- Short notices ---

void portSaveStateNotice(const char* text) { portSaveStateNoticeMade(portTr(text), text); }

void portSaveStateNoticeMade(const char* shown, const char* english) {
    fprintf(stderr, "[notice] %s\n", english);
    shared::ShowNotice(features::ToWide(shown));
}

// --- Keys and buttons ---

// Paper Cut's actions read the host's keys and controllers each frame (bindings.cpp), so an event has nothing left to do, and
// the game's own buttons are chosen in its menu (features/bindings).
int portBindingsEvent(const void*) { return 0; }
void portBindingsPageEvent(const void*) {}

// The page is drawn into the game's picture, which the host keeps clear of a phone's notch.
int portLayoutSafeRect(float*) { return 0; }

void portYourGamesSectionLead(const char* section) {
    if (std::string(section) == "Link your games") {
        ImGui::TextDisabled("%s", portTr("Link or change your games on the Play page."));
    }
}

}  // extern "C"
