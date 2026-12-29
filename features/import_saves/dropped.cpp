// A file dropped on the game's window: a save is brought in as from the page "Import a save"; anything else goes to the pages
// that take files (Mods, the linked games), as in the launcher (Paper Cut: core/settings/features/save_manager.cpp).
#include <SDL3/SDL_events.h>
#include <stdio.h>
#include <string.h>

#include <deque>
#include <filesystem>
#include <mutex>
#include <string>

#include "../../host/src/window.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "port/settings.h"
#include "port/tr.h"
#include "replays/replays.h"
#include "shared/desktop.h"
#include "shared/shared.h"
#include "shared/title_pages.h"

extern bool gPortLauncherShown;
extern "C" void portSettingsEvent(const void* sdlEvent);  // settings_ui.cpp
extern "C" void portSettingsShowSearch(const char* label);
extern "C" void portLauncherShowSettings(const char* tab);  // launcher_ui.cpp

namespace pce {
namespace import_saves {

void OpenFile(const std::string& path);  // import_saves.cpp

namespace {

std::mutex s_Mutex;
std::deque<std::string> s_Dropped;  // written by the window's thread

void Take(const char* path) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Dropped.push_back(path);
}

bool IsSaveName(const std::string& path) {
    std::string ending = std::filesystem::u8path(path).extension().u8string();
    for (char& letter : ending) {
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
    }
    // (a save of this version, from a Switch or an emulator, has always one of these names)
    if (ending == ".bin" && std::filesystem::u8path(path).filename().u8string().compare(0, 7, "data00_") == 0) {
        return true;
    }
    return ending == ".gci" || ending == ".gcs" || ending == ".sav" || ending == ".raw" || ending == ".mcp";
}

/** A replay that somebody sent: into the folder of the replays, where the list has it. */
bool TakeReplay(const std::filesystem::path& file) {
    if (file.extension() != ".pcreplay") {
        return false;
    }
    const std::filesystem::path folder = std::filesystem::u8path(replays::GetFolder());
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::filesystem::copy_file(file, folder / file.filename(), std::filesystem::copy_options::skip_existing, error);
    shared::ShowNotice(features::ToWide(error ? portTr("The file can't be read, or it is too large.")
                                              : std::string(portTr("Your replays")) + ": " + file.stem().u8string()));
    return true;
}

features::EachFrame s_Frame([] {
    static const bool s_IsSet = (host::SetDropCallback(Take), true);
    (void)s_IsSet;
    std::string path;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        const bool isFree = (features::IsFieldFree() && !features::IsPageOpen()) || (shared::IsTitleUp() && !shared::IsPageOpen());
        if (s_Dropped.empty() || (IsSaveName(s_Dropped.front()) && !isFree)) {
            return;  // (a save waits until its page can be shown, and a second one until the first is answered)
        }
        path = s_Dropped.front();
        s_Dropped.pop_front();
    }
    fprintf(stderr, "[import] a file was dropped on the window\n");
    if (IsSaveName(path)) {
        shared::Run([path] { OpenFile(path); });
        return;
    }
    if (TakeReplay(std::filesystem::u8path(path))) {
        return;
    }
    SDL_Event event;
    memset(&event, 0, sizeof(event));
    event.type = SDL_EVENT_DROP_FILE;
    event.drop.data = path.c_str();
    portSettingsEvent(&event);
});

/** The launcher has a window of its own. No save can be made there, so one that is dropped on it waits for the title screen. */
int OnLauncherEvent(const void* sdlEvent) {
    const SDL_Event* const event = static_cast<const SDL_Event*>(sdlEvent);
    if (!gPortLauncherShown || event->type != SDL_EVENT_DROP_FILE || event->drop.data == nullptr || !IsSaveName(event->drop.data)) {
        return 0;
    }
    fprintf(stderr, "[import] a save was dropped on the launcher: it waits for the title\n");
    Take(event->drop.data);
    portLauncherShowSettings("Saves/Move to another device");
    portSettingsShowSearch("Import saves");  // (alone on the page: it says there that it waits for the title)
    return 1;
}

const bool s_IsAdded = (portSettingsAddOverlay(nullptr, OnLauncherEvent), true);

}  // namespace

bool IsDropWaiting() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    return !s_Dropped.empty() && IsSaveName(s_Dropped.front());
}

}  // namespace import_saves
}  // namespace pce
