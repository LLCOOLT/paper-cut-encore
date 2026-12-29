// What Paper Cut's launcher asks for and this game doesn't have, or not yet: each answers "not there", and the launcher then
// leaves that part out. A line says what is missing; one without is of the GameCube game or of Paper Cut's tests alone.
//
// Some of these are answered for real by Paper Cut's own files. Where such a file is in extern/paper_cut, its answer counts
// and the one here isn't built (__has_include looks from extern/paper_cut/settings).
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <imgui.h>

#include <stdio.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "encore/version.h"
#include "controllers_layout.h"
#include "launcher_kersti.h"
#include "launcher_pixls.h"
#include "port/bindings.h"
#include "port/layout.h"
#include "port/pause_forms.h"
#include "port/art_recipe.h"
#include "port/calm.h"
#include "port/labs.h"
#include "port/large_text.h"
#include "port/settings.h"
#include "port/tips.h"
#include "port/together.h"
#include "settings_ui.h"
#if defined(__ANDROID__)
#include "port/android_pc.h"
#include "port/remake_music.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#endif

extern "C" {
extern const unsigned char portFontBold[];
extern const unsigned int portFontBold_size;
extern const unsigned char portFontMedium[];
extern const unsigned int portFontMedium_size;
}

// --- The linked games on the stage ---

// Missing: Kersti beside the cast needs Paper Cut's reader of Sticker Star (src/common/sticker_star_pc.c), which keeps a link
// of its own; the Pixls need one of Super Paper Mario's models (src/common/spm_stage_pc.c).
#if !__has_include("launcher_kersti.cpp")
void launcherKerstiDraw(ImDrawList*, const ImVec2*, const ImVec2*, int, float, float, bool, float) {}
void launcherSsPeelFrame(float, float) {}
#endif
#if !__has_include("launcher_pixls.cpp")
void launcherPixlsDraw(ImDrawList*, const ImVec2*, const ImVec2*, int, float, float, bool, float) {}
void launcherPixlsPageBottom(float) {}
#endif

// --- Readable text ---

// Missing: its typeface and its option; the pages keep the launcher's own letters.
#if !__has_include("features/readable_font.cpp")
bool portReadableFontOn() { return false; }
#endif

extern "C" {

#if !__has_include("features/readable_font.cpp")
int portReadableFontAtStart(const char*) { return 0; }
const unsigned char* portReadableFontData(int bold, unsigned int* size) {
    *size = bold != 0 ? portFontBold_size : portFontMedium_size;
    return bold != 0 ? portFontBold : portFontMedium;
}
#endif

// --- The game going on by itself: a save asked for before it starts (launcher_saves.cpp) ---

#if !__has_include("features/invite.cpp")
int portOnlinePeekInvite(char* out, size_t size) {
    if (size > 0) {
        out[0] = '\0';
    }
    return 0;
}
#endif

#if !__has_include("../src/common/achievements_pc.c")
void portAchievementsCoopCopyKept(int) {}
#endif
// Missing: saves over the system's cloud.
void portSettingsCloudPull(const char*) {}

// How long each step of the start took, for the log that a report carries: which one it was when somebody says it is slow.
void portStartupStage(const char* what) {
    typedef std::chrono::steady_clock Clock;
    static const Clock::time_point s_First = Clock::now();
    static Clock::time_point s_Last = s_First;
    const Clock::time_point now = Clock::now();
    const auto count = [](Clock::duration time) { return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(time).count()); };
    fprintf(stderr, "[startup] %s: +%lld ms, %lld ms in\n", what, count(now - s_Last), count(now - s_First));
    s_Last = now;
}
void portStartupNote(const char* what, unsigned long long ms) { fprintf(stderr, "[startup] %s: %llu ms\n", what, ms); }

// Missing: the pages in the game's own windows and letters instead of paper, which take their pictures out of the player's files.
int portArtMakeFolder(const char*, const char*, const char*) { return 0; }

// --- Paper Cut's own tests, and work that the GameCube game does between the launcher's frames ---

void portWatchdogFrame(void) {}
void portQuitFramesPause(int) {}
void portInterpReplayForget(void) {}
void portGpuStartFrame(void) {}
void portHdLauncherFrame(void) {}
void portRemakeArtFrame(void) {}
void portFlightFrame(float, float) {}
#if !__has_include("../src/common/remake_elf_pc.c")
int rtRemakeVersion(void) { return 0; }
#endif

// Missing: "Set up again" as a row of the menu in the game; the launcher has it on its own pages.
#if !__has_include("../src/aurora/pause_forms_aurora.c")
void portPauseAddForm(const PortPauseForm*) {}
#endif

// The launcher has the whole window: no picture of a game, no controls on it. In the game it is the hud's layer.
int portLayoutGet(PortLayout* layout) { return pce::paper_cut::GetLayout(layout); }

int portCalm(void) {
    // (declared here: the file of Paper Cut that does it otherwise, src/common/rules_pc.c, is the GameCube game's)
    static const int* const s_Less = portSettingsDeclare("less_flashing", 0, 0, 1);
    return *s_Less != 0 ? 1 : 0;
}

#if !__has_include("../src/common/large_text_pc.c")
float portLargeTextScale(void) {
    static const float SCALES[] = {1.0f, 1.25f, 1.5f, 1.75f, 2.0f};
    static const int* const s_Size = portSettingsDeclare("large_text", 0, 0, 4);
    return *s_Size > 0 && *s_Size <= 4 && portLabOn("large_text") != 0 ? SCALES[*s_Size] : 1.0f;
}
#endif

#if defined(__ANDROID__)
// Missing on Android: a file picked just before the system ended the program, and the listing of a folder's files through
// the system's picker (features/paper_cut/android.cpp has no such folder either). Nothing is linked before the first frame.
int portAndroidOrphanAdd(char* out, size_t size) {
    if (size > 0) {
        out[0] = '\0';
    }
    return 0;
}
void portAndroidListTreeCancel(int) {}
int portAndroidListTreeCount(void) { return 0; }
int portRemakeFolderPrime(void) { return 0; }
#if !__has_include("../src/common/spm_pc.c")
void portSpmInit(void) {}
#endif
#if !__has_include("../src/common/sticker_star_pc.c")
void portSsInit(void) {}
#endif
#endif

}  // extern "C"
