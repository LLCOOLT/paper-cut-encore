// The launcher over a game that stands still (pce/launcher.h): for phones, whose apps can't start themselves again. The game's
// window goes for that time, as such a system has only one, and the graphics card keeps all that the game has on it.
#include "launcher_here.h"

#include <stdio.h>
#include <stdlib.h>

#include "launcher.h"
#include "pce/audio.h"
#include "pce/gfx.h"
#include "pce/launcher.h"
#include "window.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

extern "C" const char* portTr(const char* english);  // extern/paper_cut/include/port/tr.h

namespace pce {
namespace host {

static Launch s_Launch;

void KeepLaunch(const Launch& launch) { s_Launch = launch; }

}  // namespace host

static bool IsSameGame(const host::Launch& launch) {
    return launch.game == host::s_Launch.game && launch.update == host::s_Launch.update;
}

bool HasLauncherHere() {
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    return !host::s_Launch.data.empty();
#else
    const char* const test = getenv("TTYD_LAUNCHER_BACK_HERE");
    return test != nullptr && test[0] == '1' && !host::s_Launch.data.empty();
#endif
}

LauncherAnswer ShowLauncherHere() {
    host::Launch launch = host::s_Launch;
    bool isChosen = false;
    fprintf(stderr, "[launcher] over the game, which stands still\n");
    audio::SetPaused(true);
    gfx::LeaveWindow();
    const bool isBack = host::LendWindow([&] {
        isChosen = host::RunLauncher(&launch, true);
        if (isChosen && !IsSameGame(launch)) {
            host::TellProblem(portTr("You chose another copy of the game. Close the app and open it again to play that one. Until then the one from before goes on."));
        }
    });
    audio::SetPaused(false);
    fprintf(stderr, "[launcher] %s\n", isChosen ? "back to the game" : "left without a game");
    if (!isChosen || !isBack) {
        return LAUNCHER_LEFT;
    }
    return IsSameGame(launch) ? LAUNCHER_SAME_GAME : LAUNCHER_OTHER_GAME;
}

}  // namespace pce
