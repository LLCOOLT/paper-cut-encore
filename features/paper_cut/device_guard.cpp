// What Paper Cut does before a device gives up. Its memory guard for phones is its own code (settings/features/mem_guard.cpp): started here,
// it lowers what costs memory step by step, and what this game has for that is let go here. And its graphics watchdog, whose rule
// (port/src/aurora/gfx_guard_aurora.c) counts pictures that come very late: a card that slows right down is on its way to a reset.
// The player's own choices stay in their file.
#include "shared/windows_headers.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <string>

#include "field_game.h"
#include "frame_times/frame_times.h"
#include "framework/kit.h"
#include "framework/settings.h"
#include "pce/gfx.h"
#include "pce/window.h"
#include "port/mem_guard.h"
#include "port/savestate.h"
#include "port/settings.h"
#include "port/tr.h"

extern "C" void portRemakeMemoryTrim(int step);

namespace pce {
namespace tools {
bool IsInGame();  // tool_kit/tools.h, whose game headers don't go together with those of Windows
}
}  // namespace pce

namespace {

const char QUALITY[] = "picture_quality.quality";
const int QUALITY_BALANCED = 1, QUALITY_LIGHT = 2, QUALITY_CUSTOM = 4;  // (features/picture_quality/options.txt)
const int SIZE_540 = 1, SIZE_720 = 2;                                   // (features/sharpness)

/** `key` at `value` for this run. */
void Hold(const char* key, int value, std::string* told) {
    const int* const now = portSettingsFind(key);
    if (now != nullptr && *now != value) {
        portSettingsExtraHoldRun(key, value);
        *told += (told->empty() ? "" : ", ") + std::string(key);
    }
}

void HoldQuality(int least, std::string* told) {
    const int now = pce::features::GetSetting(QUALITY);
    if (now < least || now > QUALITY_LIGHT) {
        pce::features::HoldSetting(QUALITY, least);
        *told += (told->empty() ? "" : ", ") + std::string("picture quality");
    }
}

/** Down to a size that costs less; one that is smaller already stays. (1 and 2 are the two smallest.) */
void HoldSize(int size, std::string* told) {
    const int* const now = portSettingsFind("picture_size");
    if (now != nullptr && *now != SIZE_540) {
        Hold("picture_size", size, told);
    }
}

// The rule of Paper Cut's watchdog (its PORT_GFX_SLOW_MS and PORT_GFX_SLOW_FRAMES).
const float SLOW = 250.0f;
const int SLOW_FRAMES = 20;

/** 0: nothing was slow yet, 1: what costs much is off, 2: and the picture is small. */
int s_Step = 0;

void StepDown(float milliseconds) {
    std::string told;
    if (++s_Step == 1) {
        for (const char* const key : {"supersample", "rt_lighting", "bloom", "remaster_ssao", "remaster_dof", "remaster_rim", "remaster_shadows", "post_filter",
                                      "stereo_3d", "wide_audience", "pictures_a_second", "split_screen", "p2_window"}) {
            Hold(key, 0, &told);
        }
        HoldQuality(QUALITY_LIGHT, &told);
    } else {
        HoldSize(SIZE_540, &told);
    }
    portSettingsApply();
    fprintf(stderr, "[gfx] watchdog: %d pictures on end over %.0f ms apart (the last %.0f): step %d, for this run lowered: %s\n", SLOW_FRAMES,
            static_cast<double>(SLOW), static_cast<double>(milliseconds), s_Step, told.empty() ? "nothing left" : told.c_str());
    if (!told.empty()) {
        portSaveStateNotice(portTr("Graphics slowed right down: safer settings for this session"));
    }
}

/** Tests run without a window and on a busy computer: there only TTYD_GFX_WATCHDOG=1 starts it, and ..._FAKE makes each picture later. */
void Watch() {
    static const char* const s_Asked = getenv("TTYD_GFX_WATCHDOG");
    static const bool s_IsOn = s_Asked != nullptr ? s_Asked[0] != '0' : getenv("PCE_FAST") == nullptr && getenv("PCE_HEADLESS") == nullptr;
    static const char* const s_Later = getenv("TTYD_GFX_WATCHDOG_FAKE");
    static const float s_More = s_Later != nullptr ? static_cast<float>(atof(s_Later)) : 0.0f;
    static int s_Slow = 0;
    if (!s_IsOn || s_Step >= 2) {
        return;
    }
    // (a window behind others may wait for its pictures)
    const float milliseconds = frame_times::GetLast().needed + s_More;
    s_Slow = milliseconds > SLOW && (s_Asked != nullptr || pce::gfx::IsWindowInFront()) ? s_Slow + 1 : 0;
    if (s_Slow >= SLOW_FRAMES) {
        s_Slow = 0;
        StepDown(milliseconds);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// A computer short of memory
// ---------------------------------------------------------------------------------------------------------------------

#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
struct Memory {
    unsigned left = 0, all = 0;  // megabytes, memory and page file (or swap) together; 0: unknown
};
Memory GetMemory() {
    Memory memory;
#if defined(_WIN32)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        memory.left = static_cast<unsigned>(std::min<unsigned long long>(status.ullAvailPageFile >> 20, ~0u));
        memory.all = static_cast<unsigned>(std::min<unsigned long long>(status.ullTotalPageFile >> 20, ~0u));
    }
#else
    if (FILE* const file = fopen("/proc/meminfo", "r")) {
        char line[128], name[64];
        unsigned long kilobytes = 0;
        while (fgets(line, sizeof(line), file) != nullptr) {
            if (sscanf(line, "%63[^:]: %lu", name, &kilobytes) != 2) {
                continue;
            }
            const std::string what = name;
            memory.left += what == "MemAvailable" || what == "SwapFree" ? static_cast<unsigned>(kilobytes >> 10) : 0;
            memory.all += what == "MemTotal" || what == "SwapTotal" ? static_cast<unsigned>(kilobytes >> 10) : 0;
        }
        fclose(file);
    }
#endif
    // (for tests, as in Paper Cut's guard)
    if (const char* const left = getenv("TTYD_MEM_GUARD_ROOM")) {
        memory.left = static_cast<unsigned>(atoi(left));
    }
    return memory;
}

/**
 * As Paper Cut's newest guard does on a computer (its low_room.h): one look a second while the game plays, and three low ones in a row,
 * since Windows makes its page file larger when it is nearly full. Low is less than 1.5 GB, or a tenth of all where that is less.
 */
void WatchMemory() {
    static int s_Frames = 0, s_Low = 0, s_Steps = 0;
    static const bool s_IsTest = getenv("TTYD_MEM_GUARD_ROOM") == nullptr && (getenv("PCE_FAST") != nullptr || getenv("PCE_HEADLESS") != nullptr);
    if (s_IsTest || ++s_Frames < 60 || s_Steps >= 2) {
        return;
    }
    s_Frames = 0;
    const Memory memory = GetMemory();
    const unsigned low = memory.all == 0 ? 1024u : std::min(1536u, memory.all / 10);
    s_Low = memory.left != 0 && memory.left < low ? s_Low + 1 : 0;
    // The smallest picture only when it is short in earnest.
    if (s_Low < 3 || (s_Steps == 1 && memory.left >= low / 2)) {
        return;
    }
    s_Low = 0;
    fprintf(stderr, "[memory] %u MB left, %u are low\n", memory.left, low);
    portRemakeMemoryTrim(++s_Steps);
    portSettingsApply();
    portSaveStateNotice(portTr("Memory running low: lighter graphics for this session"));
}
#else
void WatchMemory() {}  // (a phone has the guard itself; a Mac's swap grows with the disk's free space)
#endif

// ---------------------------------------------------------------------------------------------------------------------
// A graphics chip that is too small for the game
// ---------------------------------------------------------------------------------------------------------------------

/** Characters aren't drawn on some chips. The player is told so once at each start instead of wondering about an empty stage. */
void TellMissingFigures() {
    static int s_Frames = 0;
    // Notices are shown on the title and in the game only: what is said during the logos before them would be lost.
    if (s_Frames < 0 || !(pce::tools::IsInGame() || pce::field::IsAtTitle()) || ++s_Frames < 60) {
        return;
    }
    s_Frames = -1;
    if (getenv("PCE_HEADLESS") == nullptr && !pce::gfx::GetStatistics().hasTextureTables) {
        portSaveStateNotice(portTr("This device's graphics chip can't draw all of the game: characters and objects will be missing."));
    }
}

pce::features::EachFrame s_Frame([] {
    static bool s_IsStarted = false;
    if (!s_IsStarted) {
        s_IsStarted = true;
        portMemGuardStart(portSettingsUserPath());
    }
    TellMissingFigures();
    Watch();
    WatchMemory();
});

}  // namespace

/** A step of the memory guard, 1 and on: what this game can do without. */
extern "C" void portRemakeMemoryTrim(int step) {
    std::string told;
    HoldQuality(step == 1 ? QUALITY_BALANCED : QUALITY_LIGHT, &told);
    HoldSize(step == 1 ? SIZE_720 : SIZE_540, &told);
    if (step > 1) {
        for (const char* const key : {"rt_lighting", "remaster_shadows", "wide_audience", "split_screen", "p2_window"}) {
            Hold(key, 0, &told);
        }
    }
    fprintf(stderr, "[memory] step %d, for this run lowered: %s\n", step, told.empty() ? "nothing" : told.c_str());
}
