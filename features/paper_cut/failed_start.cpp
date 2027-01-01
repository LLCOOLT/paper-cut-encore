// Help after a start that failed: a note in the user folder says that a start is under way, and goes when the game has got
// going or was ended by the player. The next start that finds it shows the launcher, which offers safe graphics when no
// picture came, and a start without mods when some were on.
#include <imgui.h>
#include <stdio.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "framework/kit.h"
#include "framework/settings.h"
#include "launcher_look.h"
#include "mods/mods.h"
#include "pce/system.h"
#include "port/boot_fail.h"
#include "port/flight.h"
#include "port/gpu_driver.h"
#include "port/mem_guard.h"
#include "port/mods.h"
#include "port/settings.h"
#include "port/soft_crash.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "shared/shared.h"

void pce_UseSafeGraphics();  // features/safe_graphics
void pce_StartIsDone();

namespace {

namespace stdfs = std::filesystem;

const char FILE_NAME[] = "starting.txt";  // the first line: whether there were pictures; then the mods that were on
const char NO_PICTURES[] = "no pictures";
const char PICTURES[] = "pictures";
const int FRAMES_SEEN = 30;             // so many, and the graphics card has shown that it can
const std::chrono::seconds GOING(60);  // a mod's files are read over the title and the first room, too

struct Start {
    bool hasFailed = false;
    bool hadPictures = true;
    std::string mods;  // a name a line
};

Start ReadStart(const stdfs::path& file) {
    Start start;
    const std::vector<std::string> lines = pce::shared::ReadLines(file);
    if (!lines.empty()) {
        start.hasFailed = true;
        start.hadPictures = lines[0] != NO_PICTURES;
        for (size_t i = 1; i < lines.size(); i++) {
            start.mods += (i > 1 ? "\n" : "") + lines[i];
        }
    }
    return start;
}

stdfs::path GetFile() { return stdfs::u8path(portSettingsUserPath()) / FILE_NAME; }

/** The start before this one, read before this one's note takes its place. */
const Start& GetLast() {
    static const Start s_Last = ReadStart(GetFile());
    return s_Last;
}

std::vector<std::string> s_ModsOn;  // of this start
bool s_IsUnderWay = false;
bool s_IsModsAsked = false;  // the question about the mods has its answer
bool s_IsSafeStart = false;

void WriteStart(const char* state) {
    std::vector<std::string> lines = {state};
    lines.insert(lines.end(), s_ModsOn.begin(), s_ModsOn.end());
    pce::shared::WriteLines(GetFile(), lines);
}

pce::features::EachFrame s_Frame([] {
    static int s_Frames = 0;
    static const auto s_From = std::chrono::steady_clock::now();
    if (!s_IsUnderWay) {
        return;
    }
    if (s_Frames < FRAMES_SEEN && ++s_Frames == FRAMES_SEEN) {
        WriteStart(PICTURES);
    }
    if (std::chrono::steady_clock::now() - s_From > GOING) {
        pce_StartIsDone();
    }
});

bool IsSafeOn() {
    const int* const isOn = portSettingsFind("safe_graphics");
    return isOn == nullptr || *isOn != 0;
}

bool HasModsQuestion() { return portModsLastStartFailed(nullptr) != nullptr && !s_IsModsAsked; }

/** The player has answered in the launcher: who closes it then isn't asked again the next time. */
void ForgetLast() {
    if (!HasModsQuestion() && !portFlightOfferShows()) {
        std::error_code error;
        stdfs::remove(GetFile(), error);
    }
}

}  // namespace

/** For the host, before the save folder is set: whether the launcher has something to offer after the last start. */
bool pce_HasStartFailed(const std::string& save) {
    const Start start = ReadStart(stdfs::u8path(save) / "paper_cut" / FILE_NAME);
    return start.hasFailed && (!start.hadPictures || !start.mods.empty());
}

/** The game starts now, with the settings and mods as they are. */
void pce_StartBegins() {
    GetLast();
    s_ModsOn.clear();
    if (pce::features::GetSetting("mods.use") != 0) {
        for (const pce::mods::Entry& mod : pce::mods::GetNextList()) {
            if (mod.isOn) {
                s_ModsOn.push_back(mod.name);
            }
        }
    }
    s_IsUnderWay = true;
    WriteStart(NO_PICTURES);
    pce::SetExitListener([] {
        pce_StartIsDone();
        portMemGuardQuit();
#if PORT_GPU_DRIVERS
        portGpuDriverQuit();  // (a driver that was still starting isn't to blame)
#endif
        portFlightQuit("closed");  // (else the next start says that it closed unexpectedly)
    });
    if (portSettingsPeek(nullptr, "safe_graphics", 0) != 0) {
        portSettingsFileFound();  // (reads the settings, which else come with the first frame)
        pce_UseSafeGraphics();
    }
}

/** It has got going, or the player ended it: it didn't fail. */
void pce_StartIsDone() {
    if (s_IsUnderWay) {
        s_IsUnderWay = false;
        std::error_code error;
        stdfs::remove(GetFile(), error);
    }
}

extern "C" {

const char* portModsLastStartFailed(const char*) {
    const Start& last = GetLast();
    return last.hasFailed && !last.mods.empty() ? last.mods.c_str() : nullptr;
}

int portModsSafeMode(void) { return s_IsSafeStart ? 1 : 0; }

void portModsSetSafeMode(int on) {
    static const int s_Own = pce::features::GetSetting("mods.use");
    s_IsModsAsked = true;
    s_IsSafeStart = on != 0;
    pce::features::HoldSetting("mods.use", on != 0 ? 0 : s_Own);
    fprintf(stderr, "[mods] a start with every mod off: %s\n", on != 0 ? "yes" : "no");
    ForgetLast();
}

// (the host shows the launcher after a start that failed, also when it is set to be skipped, so nobody else has to ask)
void portModsSetSafeAsk(int (*)(const char* names)) {}

int portBootFailedLast(void) { return GetLast().hasFailed && !GetLast().hadPictures ? 1 : 0; }

}  // extern "C"

/** The line and the button, in the launcher's offer and on the page after a crash. */
void portBootFailSafeRows() {
    static bool s_IsTurnedOn = false;
    if (portBootFailedLast() == 0) {
        return;
    }
    ImGui::TextWrapped("%s", portTr("Last time Paper Cut closed before its window opened. Safe graphics may help: the "
                                    "least the graphics card is asked for."));
    if (s_IsTurnedOn) {
        ImGui::TextWrapped("%s: %s", portTr("Safe graphics"), portTr("On"));
    } else if (int* const isOn = portSettingsFind("safe_graphics"); isOn != nullptr && *isOn == 0) {
        if (ImGui::Button(portTrLabel("Turn on Safe graphics##boot_fail_safe"))) {
            *isOn = 1;
            portSettingsSave();
            s_IsTurnedOn = true;
            fprintf(stderr, "[start] safe graphics on\n");
        }
    }
    ImGui::Separator();
}

static bool s_IsOfferDone = false;

// (the question about the mods comes first; after a crash with a report the page about it has the same rows)
bool portFlightOfferShows() {
    static const bool s_IsWanted = portBootFailedLast() != 0 && !IsSafeOn() && portCrashReportPending() == 0;
    return s_IsWanted && !s_IsOfferDone && !HasModsQuestion();
}

void portFlightOfferDraw(float scale) {
    if (!portFlightOfferShows()) {
        return;
    }
    const std::string id = std::string(portTr("Paper Cut could not start")) + "##flight_offer";
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(display.x - 32.0f, 600.0f * scale), 0.0f), ImGuiCond_Always);
    if (!ImGui::IsPopupOpen(id.c_str())) {
        ImGui::OpenPopup(id.c_str());
        fprintf(stderr, "[start] the last one had no pictures: safe graphics offered\n");
    }
    if (!ImGui::BeginPopupModal(id.c_str(), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    launcherHeading(portTr("Paper Cut could not start"), scale);
    const bool wasOn = IsSafeOn();
    portBootFailSafeRows();
    // (a setting that was changed just before, and the kept places: they have no window of their own beside this one)
    bool isClosed = portSoftCrashOfferRows(nullptr);
    if (!wasOn && IsSafeOn()) {
        ImGui::SetKeyboardFocusHere();  // the button that had a controller's focus is gone
    }
    isClosed = ImGui::Button(portTrLabel("Close##flight_offer")) || isClosed;
    if (isClosed || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        s_IsOfferDone = true;
        ForgetLast();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
