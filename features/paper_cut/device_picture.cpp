// The picture as Paper Cut's code asks for it: high dynamic range, the frame times, the theatre frame, how weak the machine
// is, a named still, and the made picture sets, which this game doesn't need or doesn't have.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "mov/manager.h"
#include "pce/display.h"
#include "pce/finish.h"
#include "pce/gfx.h"
#include "port/art_recipe.h"
#include "port/cosmetics.h"
#include "port/display.h"
#include "port/font_pc.h"
#include "port/handheld.h"
#include "port/remake_icons.h"
#include "port/settings.h"
#include "port/theatre_frame.h"
#include "port/weak_pc.h"
#include "shared/shared.h"

namespace {

typedef std::chrono::steady_clock Clock;

// ---------------------------------------------------------------------------------------------------------------------
// High dynamic range
// ---------------------------------------------------------------------------------------------------------------------

void ApplyHdr() {
    static int* const s_On = portSettingsDeclare("hdr", 0, 0, 1);
    static int* const s_White = portSettingsDeclare("hdr_paper_white", 200, 80, 400);
    static int* const s_Boost = portSettingsDeclare("hdr_boost", 0, 0, 50);
    // Off at first: the host is left as it is until the player turns it on.
    static int s_SetOn = 0, s_SetWhite = 200, s_SetBoost = 0;
    if (*s_On == s_SetOn && *s_White == s_SetWhite && *s_Boost == s_SetBoost) {
        return;
    }
    s_SetOn = *s_On;
    s_SetWhite = *s_White;
    s_SetBoost = *s_Boost;
    pce::gfx::SetHdr(s_SetOn != 0, static_cast<float>(s_SetWhite), static_cast<float>(s_SetBoost) / 100.0f);
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame times
// ---------------------------------------------------------------------------------------------------------------------

float s_Interval[PORT_PERF_SAMPLES], s_Work[PORT_PERF_SAMPLES];
int s_Next = 0, s_Count = 0;

void KeepTimes() {
    static Clock::time_point s_Before;
    const Clock::time_point now = Clock::now();
    if (s_Before != Clock::time_point()) {
        s_Interval[s_Next] = std::chrono::duration<float, std::milli>(now - s_Before).count();
        // (the wait is that of the picture shown last, on another thread: right in the mean, not for each frame)
        s_Work[s_Next] = std::max(s_Interval[s_Next] - pce::gfx::GetPaceWait(), 0.0f);
        s_Next = (s_Next + 1) % PORT_PERF_SAMPLES;
        s_Count = std::min(s_Count + 1, PORT_PERF_SAMPLES);
    }
    s_Before = now;
}

// ---------------------------------------------------------------------------------------------------------------------
// The theatre frame: the host paints curtains of its own in the bars
// ---------------------------------------------------------------------------------------------------------------------

void ApplyTheatreFrame() {
    static int s_IsOn = 0;
    const int isOn = portTheatreFrameOn();
    if (isOn != s_IsOn) {
        s_IsOn = isOn;
        pce::gfx::SetTheatreFrame(isOn != 0);
    }
}

// Found before anything asks. This game has no list of handhelds, and the ones it runs on are phones or small computers.
[[maybe_unused]] const int s_IsWeak = portWeakPcFind(0);

pce::shared::EachFrame s_Frame([] {
    ApplyHdr();
    KeepTimes();
    ApplyTheatreFrame();
});

}  // namespace

extern "C" {

void portHdrApply(void) { ApplyHdr(); }

// The display is only asked when it is to show such a picture, so "no" is known once the player has tried.
int portHdrSupported(void) { return pce::gfx::GetHdrState() != pce::gfx::HDR_UNAVAILABLE; }

int portHdrActive(void) { return pce::gfx::GetHdrState() == pce::gfx::HDR_ON; }

int portPerfOverlay(void) {
    static int* const s_Overlay = portSettingsDeclare("perf_overlay", 0, 0, 2);
    return *s_Overlay;
}

int portPerfSamples(float* interval, float* work, int max) {
    const int count = std::min(s_Count, max);
    for (int i = 0; i < count; i++) {
        const int at = (s_Next - count + i + PORT_PERF_SAMPLES) % PORT_PERF_SAMPLES;
        interval[i] = s_Interval[at];
        work[i] = s_Work[at];
    }
    return count;
}

// Its pictures are made from the GameCube's disc. Without them Paper Cut's drawing leaves the bars alone, and the host's
// own curtains stand there.
const unsigned char* portTheatreFramePicture(int, int* w, int* h) {
    *w = *h = 0;
    return nullptr;
}

// The settings folder's "screenshots", as Paper Cut has it; the picture without its own pages, like the game's.
void portShotRequest(const char* name) {
    if (name == nullptr || name[0] == '\0' || strpbrk(name, "/\\:") != nullptr) {
        return;
    }
    const std::filesystem::path folder = pce::shared::GetSaveFolder() / "screenshots";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    pce::gfx::SaveScreenshot((folder / (std::string(name) + ".png")).u8string());
}

int portRemakeMoviePlaying(void) { return mov::g_Manager != nullptr && !mov::g_Manager->m_Movies.empty(); }

// The game's picture is 16:9 everywhere, without the GameCube's wider or narrower 2D camera.
float portWidescreenEdgeScale(void) { return 1.0f; }

// Missing: larger copies of the game's textures made as they load.
void portTextureUpscaleSet(int) {}

// These hold the remake's look back on a phone in Paper Cut. Here that look is the game's own: what was chosen stands.
int portRemakeUpscale(int chosen) { return chosen; }
int portRemakeSupersample(int chosen) { return chosen; }

// The remake's icons and windows are this game's own files: no set of them is made or waited for.
int portRemakeIconsPrepState(int* done, int* total) {
    if (done != nullptr) {
        *done = 0;
    }
    if (total != nullptr) {
        *total = 0;
    }
    return PORT_REMAKE_PREP_READY;
}
int portRemakeIconsMade(void) { return 0; }
int portRemakeUiPrepState(int* done, int* total) { return portRemakeIconsPrepState(done, total); }
int portRemakeUiMade(void) { return 0; }

// Missing: the GameCube's font, a sheet of letters that Paper Cut paints over. This game's letters are an outline font.
int portFontLayout(PortFontLayout*) { return 0; }
int portFontGlyphOf(uint32_t) { return -1; }
uint8_t* portFontGlyphWidth(int) { return nullptr; }

// Missing: an item's picture as pixels; this game has them only in its layouts' compressed textures.
int portIconTexture(int, PortTexInfo*) { return 0; }

// Missing: pictures made from the GameCube's disc by recipes.
int portArtAsset(const char*, const void** data, unsigned int* size) {
    *data = nullptr;
    *size = 0;
    return 0;
}

}  // extern "C"

// The remake's lettering in place of the GameCube's: the game has it already.
bool portRemakeFontOn() { return false; }
bool portRemakeDialogueFont(bool, std::vector<uint8_t>&) { return false; }
