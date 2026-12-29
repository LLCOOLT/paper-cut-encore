// Saves the finished picture as a PNG file, for Paper Cut's Screenshot key and its photo mode.
#if defined(PCE_USE_SDL3)
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL_filesystem.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "pce/gfx.h"
#include "port/achievements.h"
#include "port/bindings.h"
#include "port/photo.h"
#include "port/view.h"
#if defined(__APPLE__) && TARGET_OS_IPHONE
#include "port/ios_pc.h"
#endif
#include "tool_kit/tools.h"
#include "screenshot/screenshot.h"

namespace pce {
namespace screenshot {
namespace {

// The presented picture is a few frames old: so many until the menu's window is gone from it.
const int WAIT_FRAMES = 6;
// In photo mode the help and the name of the last filter fade first.
const int WAIT_FRAMES_PHOTO = 14;

int s_Frames = 0;
int s_Result = 0;
time_t s_ResultAt = 0;

/**
 * The books show the pictures of the save folder; the player finds each in the system's own place for pictures too: Photos on an iPhone,
 * on a computer the folder Pictures. Not for tests, whose saves are elsewhere.
 */
bool GiveCopy(const std::filesystem::path& file) {
#if defined(__APPLE__) && TARGET_OS_IPHONE
    std::ifstream in(file, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (portIosSaveToPhotos(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size()) == 0) {
        fprintf(stderr, "[screenshot] no access to Photos\n");
        return false;
    }
    return true;
#elif defined(PCE_USE_SDL3) && !defined(__ANDROID__)
    const char* const pictures = getenv("PCE_SAVE") == nullptr ? SDL_GetUserFolder(SDL_FOLDER_PICTURES) : nullptr;
    if (pictures == nullptr || pictures[0] == '\0') {
        return false;
    }
    const std::filesystem::path folder = std::filesystem::u8path(pictures) / "Paper Cut Encore";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::filesystem::create_hard_link(file, folder / file.filename(), error);  // (the same file twice, where the disk can)
    if (error) {
        std::filesystem::copy_file(file, folder / file.filename(), error);
    }
    fprintf(stderr, "[screenshot] in Pictures: %s\n", error ? "no" : "yes");
    return std::filesystem::exists(folder / file.filename(), error);
#else
    (void)file;
    return false;
#endif
}

void Take() {
    char name[64];
    const time_t now = time(nullptr);
    strftime(name, sizeof(name), "screenshot_%Y%m%d_%H%M%S", localtime(&now));
    const std::string folder = portPhotoFolder();
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::u8path(folder), error);
    // Several in one second.
    std::string file = std::string(name) + ".png";
    for (int i = 2; std::filesystem::exists(std::filesystem::u8path(folder + "/" + file), error); i++) {
        file = std::string(name) + "_" + std::to_string(i) + ".png";
    }
    const bool isSaved = gfx::SaveScreenshot(folder + "/" + file);
    s_Result = isSaved ? 1 : -1;
    s_ResultAt = now;
    fprintf(stderr, "[screenshot] %s %s\n", file.c_str(), isSaved ? "saved" : "failed");
    if (isSaved) {
        GiveCopy(std::filesystem::u8path(folder + "/" + file));
    }
    if (isSaved && portPhotoOn() != 0) {
        portAchievementCounterAdd("photos", 1);
    }
}

void Update() {
    if (s_Frames > 0 && --s_Frames == 0) {
        Take();
    }
}
tools::Task s_Task(Update);

[[maybe_unused]] const bool s_HasKey = [] {
    portBindingsSetHandler(PORT_BIND_SCREENSHOT, [](int, int repeat) {
        if (repeat == 0) {
            Request();
        }
        return 1;
    });
    return true;
}();

}  // namespace

void Request() {
    tools::HideNotice();  // a note of the last picture shall not be on this one
    s_Frames = portPhotoOn() != 0 ? WAIT_FRAMES_PHOTO : WAIT_FRAMES;
}

bool IsPending() { return s_Frames > 0; }

bool GiveToSystem(const std::string& file) { return GiveCopy(std::filesystem::u8path(file)); }
int GetResult() { return s_Result != 0 && time(nullptr) - s_ResultAt < 3 ? s_Result : 0; }

}  // namespace screenshot
}  // namespace pce
