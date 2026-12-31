// Opens the folder with the saves in the system's file manager, and moves everything beside the program.
#include <stdlib.h>

#include <filesystem>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "encore/features.h"

#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_filesystem.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace pce {
namespace save_folder {
namespace {

namespace stdfs = std::filesystem;

void Open() {
    std::error_code error;
    const std::string folder = std::filesystem::absolute(shared::GetSaveFolder(), error).u8string();
    if (!shared::ShowFolder(folder)) {
        shared::OpenMessage(shared::GetText("SAVE_FOLDER_FAILED", {features::ToWide(folder)}));
    }
}

features::OnButton s_Open("save_folder.open", Open);

// ---------------------------------------------------------------------------------------------------------------------
// Portable mode: a file portable.txt beside the program has the next start use the folder "data" there (host/src/launch.cpp)
// ---------------------------------------------------------------------------------------------------------------------

#if defined(PCE_USE_SDL3) && !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
/** The folder beside the program: of the AppImage on Linux, of the .app on a Mac. */
stdfs::path GetProgramPlace() {
    if (const char* image = getenv("APPIMAGE")) {
        return stdfs::path(image).parent_path();
    }
    const char* const base = SDL_GetBasePath();
    stdfs::path place = base != nullptr ? stdfs::u8path(base).parent_path() : stdfs::path();
    for (stdfs::path part = place; part.has_relative_path(); part = part.parent_path()) {
        if (part.extension() == ".app") {
            place = part.parent_path();
        }
    }
    return place;
}

void ChangePortable() {
    features::CloseAllPages();
    const stdfs::path place = GetProgramPlace(), marker = place / "portable.txt", data = place / "data";
    std::error_code error;
    bool isDone = false;
    if (stdfs::exists(marker, error)) {
        isDone = stdfs::remove(marker, error);
    } else {
        // What is there from an earlier time stays, under what comes now, in a backup of its own.
        stdfs::create_directories(data / "save", error);
        const std::string here = stdfs::absolute(shared::GetSaveFolder(), error).u8string();
        for (const char* name : {"games.txt", "updates.txt"}) {  // (which copy of the game: host/src/known_games.h)
            const stdfs::path games = shared::GetSaveFolder().parent_path() / name;
            if (stdfs::exists(games, error)) {
                stdfs::copy_file(games, data / name, stdfs::copy_options::overwrite_existing, error);
            }
        }
        isDone = shared::WriteLines(data / "save" / "move_from.txt", {here}) && shared::WriteLines(marker, {"Paper Cut Encore keeps everything in the folder data beside this file."});
    }
    shared::OpenMessage(isDone ? shared::GetText("SAVE_FOLDER_PORTABLE_DONE") : shared::GetText("SAVE_FOLDER_PORTABLE_FAILED", {features::ToWide(place.u8string())}));
}

void AskPortable() {
    features::Page page;
    page.text = [] {
        std::error_code error;
        return shared::GetText(stdfs::exists(GetProgramPlace() / "portable.txt", error) ? "SAVE_FOLDER_PORTABLE_LEAVE" : "SAVE_FOLDER_PORTABLE_ASK");
    };
    page.rows = [] { return std::vector<features::Page::Row>{{shared::GetText("SAVE_FOLDER_PORTABLE_YES"), ChangePortable}}; };
    features::OpenPage(page);
}
#else
void AskPortable() {
#if defined(_WIN32)
    std::error_code error;
    shared::OpenMessage(shared::GetText("SAVE_FOLDER_PORTABLE_ALWAYS", {features::ToWide(stdfs::absolute(shared::GetSaveFolder(), error).u8string())}));
#else
    shared::OpenMessage(shared::GetText("SAVE_FOLDER_PORTABLE_NONE"));
#endif
}
#endif

features::OnButton s_Portable("save_folder.portable", AskPortable);

}  // namespace
}  // namespace save_folder
}  // namespace pce
