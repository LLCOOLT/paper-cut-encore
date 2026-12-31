// What Paper Cut does once as its program starts, in this game: a handheld computer's own settings the first time, the
// known controllers, a friend's invite link, and the set of mods that a file was played with.
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include <string>

#include "framework/kit.h"
#include "framework/package.h"
#include "mod_sets.h"
#include "other_program.h"
#include "port/mem_guard.h"
#include "port/handheld.h"
#include "port/handheld_pc.h"
#include "port/online.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "shared/save_files.h"

extern "C" {
// settings/features/invite.cpp
void portOnlineInvite(const char* url);
void portOnlineInviteEvent(const void* sdlEvent);
void portOnlineInviteArgs(int* argc, char** argv);
int portOnlineTakeInvite(char* out, size_t size);
int portOnlinePeekInvite(char* out, size_t size);
// settings/features/controllers.cpp
void portControllersInit(const char* userPath);
void portTitleOpenMultiplayer(void);  // features/title_menu/title_menu.cpp
}

#ifdef _WIN32
// From the headers of Windows, which don't go together with the ones the game's files are built with.
extern "C" __declspec(dllimport) long __stdcall RegGetValueW(void* key, const wchar_t* path, const wchar_t* name, unsigned long flags,
                                                             unsigned long* type, void* data, unsigned long* size);
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void* module, wchar_t* name, unsigned long size);
#endif

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
#include <SDL3/SDL_system.h>
#define PCE_IS_PHONE
#endif

extern "C" void portSettingsChangesQuiet(int quiet);  // extern/paper_cut/settings/features/soft_crash.cpp

namespace {

using namespace pce;

}  // namespace

/** Not the player's changes: after a crash nobody shall be asked whether to undo them. */
static void SaveOwnChoice() {
    portSettingsChangesQuiet(1);
    portSettingsSave();
    portSettingsChangesQuiet(0);
}

/**
 * The first start on a phone: a picture as wide as its screen, or a fifth of that stays black. A tablet's is higher than 16:9 already.
 * The first start on a handheld that Paper Cut knows: full screen, its screen's shape, larger text, Battery saver on battery. Before
 * the launcher shows (launcher_window.cpp), so that its pages have them, too, and what the player chooses there stays.
 */
void pce_SetHandheldUp() {
    static bool s_IsDone = false;
    if (s_IsDone) {
        return;
    }
    s_IsDone = true;
    char profile[256] = "";
    if (portSettingsFileFound() != 0) {
        return;
    }
#ifdef PCE_IS_PHONE
    if (!SDL_IsTablet()) {
        portSettingsSetKey("aspect_ratio", "6");  // the window's (features/wide_picture)
        portSettingsSetKey("wide_hud", "1");
        SaveOwnChoice();
    }
    return;
#endif
    if (portLowEndPc() != 0) {
        portSettingsSetKey("picture_size", "2");  // 720 lines (features/sharpness); Graphics > Picture size takes it back
        fprintf(stderr, "[start] a weak computer: 720 lines to begin with\n");
    }
    // (the others first: a system like the Steam Deck's says on them, too, that it is one)
    if (portHandheldPcProfile(profile, sizeof(profile)) == 0) {
        if (portSteamDeck() == 0) {
            if (portLowEndPc() != 0) {
                SaveOwnChoice();
            }
            return;
        }
        snprintf(profile, sizeof(profile), "fullscreen=1\naspect_ratio=3\nwide_hud=1\ntext_scale=115\n");  // (3: 16:10)
    }
    for (char* line = strtok(profile, "\n"); line != nullptr; line = strtok(nullptr, "\n")) {
        if (char* const equals = strchr(line, '=')) {
            *equals = '\0';
            portSettingsSetKey(line, equals + 1);
        }
    }
    SaveOwnChoice();
}

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// Invite links, papercut-encore://join/CODE
// ---------------------------------------------------------------------------------------------------------------------

#ifdef _WIN32
/** Whether the links open this program, or nothing yet: another copy's stay as they are. */
bool AreLinksFree() {
    void* const currentUser = reinterpret_cast<void*>(static_cast<intptr_t>(static_cast<int32_t>(0x80000001)));
    const unsigned long ONLY_TEXT = 2;
    wchar_t command[2048], program[1024];
    unsigned long size = sizeof(command);
    if (RegGetValueW(currentUser, L"Software\\Classes\\papercut-encore\\shell\\open\\command", nullptr, ONLY_TEXT, nullptr,
                     command, &size) != 0) {
        return true;
    }
    const unsigned long length = GetModuleFileNameW(nullptr, program, 1024);
    return length > 0 && length < 1024 && wcsstr(command, program) != nullptr;
}
#endif

void ReadInvite() {
    if (const char* const link = getenv("PCE_INVITE")) {  // from the program's arguments (host/src/launch.cpp)
        portOnlineInvite(link);
    }
#ifdef _WIN32
    const bool isTest = getenv("PCE_HEADLESS") != nullptr || getenv("PCE_FAST") != nullptr;
    if (!isTest) {
        paper_cut::ReturnPaperCutLinks();
    }
    if (!isTest && AreLinksFree()) {
        int count = 0;
        char* none[] = {nullptr};
        portOnlineInviteArgs(&count, none);  // makes this program the one that opens them
    }
#endif
}

/** Nobody is taken into a room without being asked. The page waits until the player can walk. */
void AskAboutInvite() {
    static bool s_IsAsked = false;
    char code[16];
    if (portOnlinePeekInvite(code, sizeof(code)) == 0) {
        s_IsAsked = false;
        return;
    }
    if (s_IsAsked || portStateSyncOn() != 0) {
        return;
    }
    if (!features::IsInGame()) {
        // On the title the Multiplayer page opens, which offers the room (online_page.cpp), as in Paper Cut.
        static bool s_IsShown = false;
        if (!s_IsShown) {
            s_IsShown = true;
            portTitleOpenMultiplayer();
        }
        return;
    }
    s_IsAsked = true;
    features::Page page;
    page.text = [] { return features::ToWide(portTr("Join the invite's room")) + u"?"; };
    page.rows = [] {
        return std::vector<features::Page::Row>{{features::ToWide(portTr("Join")), [] {
                                                     char taken[16];
                                                     features::CloseAllPages();
                                                     if (portOnlineTakeInvite(taken, sizeof(taken)) != 0) {
                                                         portStateSyncJoin(taken);
                                                     }
                                                 }},
                                                {features::ToWide(portTr("Not now")), [] {
                                                     char taken[16];
                                                     portOnlineTakeInvite(taken, sizeof(taken));
                                                     features::CloseAllPages();
                                                 }}};
    };
    features::OpenPage(page);
}

/** A link opened while the program runs comes this way on a Mac and on phones. */
int OnEvent(const void* event) {
    portOnlineInviteEvent(event);
    return 0;
}

[[maybe_unused]] const bool s_IsAdded = [] {
    portSettingsAddOverlay(nullptr, OnEvent);
    return true;
}();

// ---------------------------------------------------------------------------------------------------------------------

/** One of the four places for a file: a new file in it takes over the note at its first save. */
std::string GetFileId(int slot) { return "file" + std::to_string(slot + 1); }

const shared::WhenSaved s_Saved([](int slot, const std::string&) { portModSetsSaved(GetFileId(slot).c_str()); });
const shared::WhenLoaded s_Loaded([](int slot) { portModSetsLoaded(GetFileId(slot).c_str()); });

features::EachFrame s_Frame([] {
    static bool s_IsStarted = false;
    if (!s_IsStarted) {
        s_IsStarted = true;
        pce_SetHandheldUp();
        portMemGuardStart(portSettingsUserPath());  // (it does its work on phones only)
#ifdef PCE_USE_SDL3
        portControllersInit(portSettingsUserPath());  // hundreds of controllers that the system has no layout for
#endif
        ReadInvite();
    }
    AskAboutInvite();
});

}  // namespace
