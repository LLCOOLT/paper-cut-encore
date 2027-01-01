// The graphics gone while the game runs, as Paper Cut answers it (its settings/features/gpu_lost.cpp): the card was reset or switched
// off, or its driver never comes back. The place is kept as for quick resume, the program starts itself again and says why; a second
// time within ten minutes it asks first and offers Safe graphics. A phone's app can't start itself: a box says that it closes, and the
// next start says it once more.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#ifndef _WIN32
#include <unistd.h>
#endif

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "framework/kit.h"
#include "hud/hud.h"
#include "pce/gfx.h"
#include "pce/lost.h"
#include "port/flight.h"
#include "port/offscreen.h"
#include "port/restart.h"
#include "port/savestate.h"
#include "port/settings.h"
#include "port/tr.h"
#include "quick_resume/quick_resume.h"

void pce_StartIsDone();  // failed_start.cpp
std::string pce_TellLastSeconds(size_t count);  // flight.cpp

extern "C" {
void portRestartAfterLoss(int toLauncher, int kept);  // restart.cpp
SDL_Window* aurora_get_window(void);                  // launcher_window.cpp
}

namespace {

const int TOGETHER = 10;      // minutes: a second loss within them is counted with the first
const int HANGS_AFTER = 60;   // seconds in one call of the driver
enum { SAY_NOTHING, SAY_AGAIN, SAY_CLOSED };
enum { SAFE = 1, AGAIN, CLOSE };

int* const s_Count = portSettingsDeclare("gpu_lost", 0, 0, 9);
int* const s_At = portSettingsDeclare("gpu_lost_at", 0, 0, 0x7fffffff);  // minutes since 1970
int* const s_Say = portSettingsDeclare("gpu_lost_say", SAY_NOTHING, 0, SAY_CLOSED);

std::atomic<bool> s_IsLost{false};
std::thread::id s_GameThread;
std::atomic<int> s_Frames{0};

void Count() {
    const int now = static_cast<int>(time(nullptr) / 60), since = now - *s_At;
    *s_Count = *s_Count <= 0 || since < 0 || since > TOGETHER ? 1 : *s_Count < 9 ? *s_Count + 1 : 9;
    *s_At = now;
}

// For testing: after so many frames of play the card counts as gone. No box is opened then and no program is started: they are written
// into the log, and TTYD_GPU_LOSE_ANSWER (1 Safe graphics, 2 Restart now) answers the box.
const char* const s_Test = getenv("TTYD_GPU_LOSE_AT");

[[noreturn]] void End() {
    pce_StartIsDone();
    portFlightQuit("the graphics card was lost");  // (the player has been told already)
    fprintf(stderr, "[gpu lost] closed\n");
    fflush(nullptr);
    _exit(0);  // no destructors: the game's threads are still there, and the card isn't
}

int Ask(bool isKept) {
    const int* const safe = portSettingsFind("safe_graphics");
    const bool isSafe = safe != nullptr && *safe != 0;
    std::string text = portTr("The graphics card stopped twice in a few minutes.");
    if (isKept) {
        text += std::string("\n") + portTr("Where you were is kept.");
    }
    text += "\n\n";
    text += portTr(isSafe ? "Safe graphics is already on. Update the graphics driver (from the maker of your graphics card or PC), then "
                            "start Paper Cut again."
                          : "Try Safe graphics: the least the graphics card is asked for. Updating the graphics driver (from the maker "
                            "of your graphics card or PC) can help too.");
    const std::string labels[3] = {portTr("Try Safe graphics"), portTr("Restart now"), portTr("Close")};
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, SAFE, labels[0].c_str()},
                                                {0, AGAIN, labels[1].c_str()},
                                                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, CLOSE, labels[2].c_str()}};
    SDL_MessageBoxData box = {};
    box.flags = SDL_MESSAGEBOX_WARNING | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
    box.window = aurora_get_window();
    box.title = "Paper Cut Encore";
    box.message = text.c_str();
    box.buttons = isSafe ? buttons + 1 : buttons;
    box.numbuttons = isSafe ? 2 : 3;
    int button = 0;
    if (s_Test != nullptr) {
        fprintf(stderr, "[gpu lost] box: %s\n[gpu lost] buttons: %s | %s | %s\n", text.c_str(), isSafe ? "-" : labels[0].c_str(), labels[1].c_str(),
                labels[2].c_str());
        const char* const answer = getenv("TTYD_GPU_LOSE_ANSWER");
        return answer != nullptr ? atoi(answer) : CLOSE;
    }
    return portShowMessageBox(&box, &button) && button > 0 ? button : CLOSE;  // (no box here: closed, and no start after start)
}

/** On the game's thread, inside the call that failed. It doesn't return: nothing can be drawn any more. */
void Act() {
    const bool isKept = pce::hud::IsInGame() && pce::quick_resume::KeepNow();
    Count();
    const bool canRestart = portRestartSupported() != 0;
    fprintf(stderr, "[gpu lost] %d in a row, the place is %s: %s\n", *s_Count, isKept ? "kept" : "the one kept last",
            !canRestart ? "this app closes" : *s_Count >= 2 ? "asking" : "starting again");
    *s_Say = SAY_CLOSED;
    portSettingsSave();  // (a box may be the last that this program does)
    if (canRestart && *s_Count >= 2) {
        const int button = Ask(isKept);
        if (button == CLOSE) {
            *s_Say = SAY_NOTHING;
            portSettingsSave();
            End();
        }
        int* const safe = portSettingsFind("safe_graphics");
        if (button == SAFE && safe != nullptr) {
            *safe = 1;
            fprintf(stderr, "[gpu lost] Safe graphics from the next start\n");
        }
    }
    if (canRestart) {
        *s_Say = SAY_AGAIN;
        if (s_Test != nullptr) {
            portSettingsSave();
            fprintf(stderr, "[gpu lost] it would start again now\n");
            End();
        }
        std::this_thread::sleep_for(std::chrono::seconds(2));  // (a driver that was reset is there again)
        portRestartAfterLoss(!pce::hud::IsInGame(), isKept);
        *s_Say = SAY_CLOSED;
        portSettingsSave();
    }
    std::string text = portTr("The graphics card stopped, so Paper Cut has to close. Open it again to go on.");
    if (isKept) {
        text += std::string("\n") + portTr("Where you were is kept.");
    }
    portShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Paper Cut Encore", text.c_str(), aurora_get_window());
    End();
}

/** Any thread. Before the first pictures it is a start that failed (failed_start.cpp). */
void OnLost(const char* what) {
    if (s_Frames < 30) {
        return;
    }
    // (from what is kept already: the card is asked nothing more, and the renderer may be in the middle of something)
    fprintf(stderr, "[gpu lost] %s\n[gpu lost] on %s\n%s", what, pce::gfx::GetCardText(), pce_TellLastSeconds(10).c_str());
    s_IsLost = true;
    if (std::this_thread::get_id() == s_GameThread) {
        Act();
    }
    // The game's thread answers at the end of its frame, or in the next call that fails; if it doesn't come to that, it stands still.
    std::this_thread::sleep_for(std::chrono::seconds(20));
    Count();
    *s_Say = SAY_CLOSED;
    portSettingsSave();
    End();
}

/** A driver that never comes back says nothing. A call that lasts for a minute of this program's own time is one. */
void Watch() {
    unsigned long long call = 0;
    for (int seconds = 0;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const unsigned long long now = pce::gfx::GetLongestDriverCall();
        seconds = now != 0 && now == call ? seconds + 1 : 0;
        call = now;
        if (seconds >= HANGS_AFTER && !s_IsLost) {
            fprintf(stderr, "[gpu lost] the driver hasn't come back from a call for %d s: this program ends, the place is the one kept last\n"
                    "[gpu lost] on %s\n%s", seconds, pce::gfx::GetCardText(), pce_TellLastSeconds(10).c_str());
            Count();
            *s_Say = SAY_CLOSED;
            portSettingsSave();
            End();
        }
    }
}

pce::features::EachFrame s_Frame([] {
    static int s_Shown = 0;
    static int s_Played = 0;
    if (s_Frames == 0) {
        s_GameThread = std::this_thread::get_id();
        pce::gfx::SetLostListener(OnLost);
        std::thread(Watch).detach();
    }
    s_Frames = s_Frames < 1000 ? s_Frames + 1 : 1000;
    if (s_IsLost) {
        Act();
    }
    if (!pce::hud::IsInGame()) {
        s_Shown = 0;
        return;
    }
    if (s_Test != nullptr && ++s_Played == atoi(s_Test)) {
        OnLost("a test");
    }
    if (*s_Say != SAY_NOTHING && ++s_Shown == 45) {
        std::string text = portTr(*s_Say == SAY_AGAIN ? "The graphics card stopped, so Paper Cut started again."
                                                      : "Last time the graphics card stopped, so Paper Cut closed. If it happens again, try "
                                                        "Safe graphics.");
        if (portCrashReportLast() != nullptr) {
            text += std::string("\n") + portTrf("A report is ready in the settings, under \"%s\".", portTr("Report a problem"));
        }
        portSaveStateNotice(text.c_str());
        *s_Say = SAY_NOTHING;
        portSettingsSave();
    }
});

}  // namespace
