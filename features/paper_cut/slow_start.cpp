// A start that takes long says what it is at (Paper Cut's boot_fail): a minute without the game's main loop brings a window that
// names the stage. The start goes on behind it. host/src/main.cpp tells the stages.
#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "port/tr.h"

#if defined(_WIN32)
#include "shared/windows_headers.h"
#endif

namespace {

const int LONGEST = 60;  // seconds
const int GRAPHICS = 1;  // the first stage that has the settings, and with them the language
const char* const NAMES[] = {"reading your settings", "starting the graphics", "looking for controllers", "opening the window",
                                         "reading your games"};
std::atomic<int> s_Stage{-1};
std::atomic<bool> s_IsDone{false}, s_IsQuiet{false};

void Watch() {
    for (int second = 0; second < LONGEST; second++) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (s_IsDone) {
            return;
        }
    }
    const char* const name = NAMES[s_Stage];
    fprintf(stderr, "[startup] still starting, after %d seconds: %s\n", LONGEST, name);
#if defined(_WIN32)
    if (s_IsQuiet) {
        return;
    }
    const auto say = [](const char* english) { return std::string(s_Stage >= GRAPHICS ? portTr(english) : english); };
    char line[512];
    snprintf(line, sizeof(line), say("Paper Cut is still starting, after %d seconds: %s.").c_str(), LONGEST, say(name).c_str());
    const std::string text = std::string(line) + "\n\n" + say("It goes on by itself. If its window stays black, close it and start it again.");
    std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
    MessageBoxW(nullptr, wide.c_str(), L"Paper Cut Encore", MB_OK | MB_ICONINFORMATION);
#endif
}

/** Tests: $TTYD_START_HOLD="STAGE:SECONDS" stops the start there, the first stage being 0. */
void Hold(int stage) {
    const char* const hold = getenv("TTYD_START_HOLD");
    int at = 0, seconds = 0;
    if (hold != nullptr && sscanf(hold, "%d:%d", &at, &seconds) == 2 && at == stage) {
        std::this_thread::sleep_for(std::chrono::seconds(seconds));
    }
}

}  // namespace

/** The start has come to this stage (its place in NAMES); the first call begins the watch. `isQuiet`: only a line in the log. */
void pce_TellStartStage(int stage, bool isQuiet) {
    s_IsQuiet = isQuiet;
    if (s_Stage.exchange(stage) < 0) {
        std::thread(Watch).detach();
    }
    Hold(stage);
}

/** The game runs. */
void pce_EndStart() { s_IsDone = true; }
