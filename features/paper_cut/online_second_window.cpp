// Player 2's window of Paper Cut (port/p2_window.h, settings/features/p2_window.cpp has the window). The other players' view is drawn
// before player 1's (features/stereo_3d), comes back from the graphics card half as large, and goes to that window here.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include <chrono>
#include <thread>

#include "coop/split.h"
#include "companion.h"
#include "framework/kit.h"
#include "paper_cut/online_rows.h"
#include "pce/finish.h"
#include "port/p2_window.h"

namespace {

const pce::paper_cut::Row s_Setting("p2_window", 0);

#if defined(_WIN32)
/** This game's own window isn't SDL's here, so nobody else asks for SDL's events: the window has a thread for both. */
void Run() {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fprintf(stderr, "[p2window] no video: %s\n", SDL_GetError());
        return;
    }
    for (;;) {
        SDL_Event events[32];
        SDL_PumpEvents();
        const int count = SDL_PeepEvents(events, 32, SDL_GETEVENT, SDL_EVENT_WINDOW_FIRST, SDL_EVENT_WINDOW_LAST);
        for (int i = 0; i < count; i++) {
            portP2WindowEvent(&events[i]);
        }
        portP2WindowDraw();
        std::this_thread::sleep_for(std::chrono::milliseconds(portP2WindowSetting() != 0 ? 8 : 100));
    }
}
#endif

/** For tests, which show no window: $PCE_SECOND_WINDOW names a file, and each time that it isn't there it gets the newest picture (PPM). */
void SaveForTest(const pce::gfx::Picture& picture) {
    static const char* const s_Path = getenv("PCE_SECOND_WINDOW");
    if (s_Path == nullptr || s_Path[0] == '\0') {
        return;
    }
    if (FILE* old = fopen(s_Path, "rb")) {
        fclose(old);
        return;
    }
    if (FILE* file = fopen(s_Path, "wb")) {
        fprintf(file, "P6 %d %d 255\n", static_cast<int>(picture.width), static_cast<int>(picture.height));
        for (size_t i = 0; i + 3 < picture.pixels.size(); i += 4) {
            fwrite(&picture.pixels[i], 1, 3, file);
        }
        fclose(file);
    }
}

pce::features::EachFrame s_Frame([] {
    static bool s_IsStarted = false;
    if (s_Setting == 0 && !s_IsStarted) {
        return;
    }
#if defined(_WIN32)
    if (!s_IsStarted) {
        std::thread(Run).detach();
    }
#else
    if (!s_IsStarted) {
        // (its events come with those of the game's own window)
        SDL_AddEventWatch([](void*, SDL_Event* event) { return portP2WindowEvent(event) == 0; }, nullptr);
    }
    SDL_RunOnMainThread([](void*) { portP2WindowDraw(); }, nullptr, false);
#endif
    s_IsStarted = true;
    pce::gfx::Picture picture;
    if (!pce::companion::IsMenuAway() && pce::gfx::TakeOtherPicture(&picture)) {  // (else it is the second screen's)
        SaveForTest(picture);
        portP2WindowPresentFrame(picture.pixels.data(), picture.width, picture.height);
    }
});

}  // namespace

extern "C" {

int portP2WindowSetting(void) { return s_Setting != 0; }
int portP2WindowActive(void) { return pce::split::GetKind() == pce::split::KIND_WINDOW; }

}  // extern "C"
