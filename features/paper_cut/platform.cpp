// What Paper Cut's code asks about the program and the last run (extern/paper_cut/include/port: practice.h, versions.h,
// settings.h, soft_crash.h, flight.h, resume.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "encore/features.h"
#include "encore/tools.h"
#include "encore/version.h"
#include "port/flight.h"
#include "port/linked_tex.h"
#include "port/mem_guard.h"
#include "port/mods.h"
#include "port/practice.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/soft_crash.h"
#include "port/statesync.h"
#include "port/safe_graphics.h"
#include "port/gpu_start.h"
#include "port/versions.h"
#include "quick_resume/quick_resume.h"
#include "reports/scrub.h"
#include "shared/save_files.h"
#include "shared/shared.h"

namespace pce {
namespace host {
const std::string& GetOpenLog();  // host/src/launch.h
}
}  // namespace pce

namespace {

namespace stdfs = std::filesystem;
using namespace pce;

const size_t LOG_KEPT = 64 * 1024;
const std::chrono::minutes SAME_RUN(2);

/** This run's log, as host/src/launch.cpp names it; the run before's is beside it. */
stdfs::path GetLog(bool isLast) {
    const char* own = getenv("PCE_LOG");
    const stdfs::path log = own != nullptr ? stdfs::u8path(own)
                                           : stdfs::u8path(shared::GetSaveFolder().u8string()).parent_path() / "logs" / "log.txt";
    // (in the launcher the last run's log still has its own name)
    isLast = isLast && stdfs::u8path(host::GetOpenLog()).lexically_normal() == log.lexically_normal();
    return isLast ? log.parent_path() / stdfs::u8path("previous-" + log.filename().u8string()) : log;
}

/** The end of a file, from the beginning of a line. */
std::string ReadEnd(const stdfs::path& path, size_t most) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return "";
    }
    const size_t size = static_cast<size_t>(file.tellg());
    const size_t from = size > most ? size - most : 0;
    file.seekg(static_cast<std::streamoff>(from));
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (from > 0) {
        const size_t line = text.find('\n');
        text.erase(0, line == std::string::npos ? 0 : line + 1);
    }
    return text;
}

/**
 * The report of the last crash as a text, in Paper Cut's user folder and in the form its pages read. The program itself
 * writes a dump for the debugger, or only its log.
 */
struct Report {
    std::string path;
    bool isNew = false;  // the last run crashed

    Report() {
        const stdfs::path file = stdfs::u8path(portSettingsUserPath()) / "last_crash.txt";
        path = file.u8string();
        std::error_code error, noDump;
        const stdfs::path last = GetLog(true);
        const std::string log = ReadEnd(last, LOG_KEPT);
        const stdfs::file_time_type ended = stdfs::last_write_time(last, error);
        if (error) {
            return;
        }
        std::string what;
        // (a line of its own, as host/src/crash.cpp writes it, and the first one: a second fault comes of the first)
        const size_t at = log.compare(0, strlen("Crash: "), "Crash: ") == 0 ? 0 : log.find("\nCrash: ");
        if (at != std::string::npos) {
            const size_t from = at + strlen("Crash: ") + (log[at] == '\n' ? 1 : 0);
            what = log.substr(from, log.find_first_of("\r\n", from) - from);
        }
        const stdfs::file_time_type dumped = stdfs::last_write_time(shared::GetCrashReport(), noDump);
        const bool hasDump = !noDump && dumped > ended - SAME_RUN && dumped < ended + SAME_RUN;
        // The card stopped (device_lost.cpp): the player was told then. Only after the program closed is the report offered as well;
        // one that started itself again goes on with the game, and the report is there to be sent.
        const bool isLost = what.empty() && log.find("[gpu lost] on ") != std::string::npos;
        const bool isOffered = !isLost || log.find("[gpu lost] closed") != std::string::npos;
        if (isLost) {
            what = "the graphics card or its driver stopped";
        }
        if (!hasDump && what.empty()) {
            return;
        }
        std::error_code isUntold;
        if (stdfs::last_write_time(file, isUntold) == ended && !isUntold) {
            return;  // (told before: the launcher was left without a game since)
        }
        isNew = isOffered;
        std::ofstream out(file, std::ios::binary);
        // (the line with the version tells whose crash it was: the window after a crash looks for the id)
        out << "Paper Cut: Encore " PCE_BUILD "\nversion: Switch (" PORT_GAME_ID ")\n*** crash: " << (what.empty() ? "the game crashed" : what) << "\n";
        if (log.find("\nOut of memory") != std::string::npos) {
            out << "message: out of memory\n";  // (the window after a crash tells what helps)
        }
        if (hasDump) {
            out << "The dump for a debugger: " << shared::GetCrashReport().filename().u8string() << " among the logs\n";
        }
        out << "\n" << reports::Scrub(log);  // (one button puts the file on the clipboard as it is)
        out.close();
        stdfs::last_write_time(file, ended, error);  // when it crashed, not when this was written
    }
};

// A report of this game goes to its own project.
[[maybe_unused]] const bool s_HasIssuesPage = [] {
    gPortIssuesPage = "https://github.com/LLCOOLT/paper-cut-encore/issues";
    return true;
}();

// So do its invite links: each program can join only its own rooms.
[[maybe_unused]] const bool s_HasInviteScheme = [] {
    gPortInviteScheme = "papercut-encore";
    return true;
}();

const Report& GetReport() {
    static const Report s_Report;
    return s_Report;
}

}  // namespace

extern "C" {

// (what is kept for a tool is beside everything else)
const char* portPracticeUserDir(void) { return portSettingsUserPath(); }

const PortVersionInfo* portVersionSelf(void) {
    // The id begins like the game's own on its cartridge and is no GameCube disc's.
    static const PortVersionInfo s_Self = {PORT_GAME_ID, "the Nintendo Switch remake", "Switch", "switch", PORT_GAME_ID, 0, 0, 1};
    return &s_Self;
}

// The graphics card, as the host tells its log at the start (host/src/vulkan/device.cpp): "NAME, Vulkan 1.3...".
const char* portCrashGpu(void) {
    static std::string s_Name;
    if (s_Name.empty()) {
        std::ifstream log(GetLog(false), std::ios::binary);
        std::string line;
        for (int i = 0; i < 400 && std::getline(log, line); i++) {
            const size_t end = line.find(", Vulkan ");
            if (end != std::string::npos) {
                const size_t mark = line.compare(0, 1, "[") == 0 ? line.find("] ") : std::string::npos;
                const size_t from = mark == std::string::npos ? 0 : mark + 2;
                s_Name = line.substr(from, end - from);
                break;
            }
        }
    }
    return s_Name.c_str();
}

const char* portCrashReportLast(void) {
    std::error_code error;
    const std::string& path = GetReport().path;
    return stdfs::is_regular_file(stdfs::u8path(path), error) ? path.c_str() : nullptr;
}
int portCrashReportFound(void) { return GetReport().isNew ? 1 : 0; }
static bool s_IsDismissed = false;
int portCrashReportPending(void) {
    // Read once: switching it back on is meant for the next start, not for the crash that is long told.
    static const bool s_IsWanted = portSettingsPeek(nullptr, "crash_notice", 1) != 0;
    return GetReport().isNew && !s_IsDismissed && s_IsWanted ? 1 : 0;
}
void portCrashReportDismiss(void) { s_IsDismissed = true; }

void portCrashLogLine(const char* text) { fprintf(stderr, "%s\n", text); }

size_t portCrashLogTail(char* out, size_t size) { return portCrashLogKeep(out, size); }

// The one graphics interface here is Vulkan, and it starts in one way.
const char* portGpuStartWhy(void) { return ""; }
int portSafeGraphicsAtStart(void) { return 0; }

size_t portCrashLogKeep(char* out, size_t size) {
    const std::string log = size > 0 ? ReadEnd(GetLog(false), size - 1) : "";
    memcpy(out, log.data(), log.size());
    if (size > 0) {
        out[log.size()] = '\0';
    }
    return log.size();
}

// Missing: mods that replace the files of a linked game.
void portModsHostFilesApply(void) {}

// One that quick resume would take at the next start: made after the save that the file has now.
int portResumeHave(void) {
    const int slot = shared::GetSlot();
    if (!quick_resume::IsOn() || slot < 0 || slot >= 4 || !pce_IsReplayOff()) {
        return 0;
    }
    const std::vector<std::string> mark = shared::ReadLines(shared::GetSaveFolder() / ("resume_" + std::to_string(slot) + ".mark"));
    return !mark.empty() && !mark[0].empty() && mark[0] == shared::GetSaveMark(slot) ? 1 : 0;
}

void portResumeForget(const char* gameId, int slot) {
    if (strcmp(gameId, PORT_GAME_ID) != 0) {
        return;  // a GameCube game's save was replaced (save_transfer.cpp), not one of this game's
    }
    for (int i = 0; i < 4; i++) {
        if (slot == i || slot < 0) {
            std::error_code error;
            const std::string name = "resume_" + std::to_string(i);
            stdfs::remove(shared::GetSaveFolder() / (name + ".mark"), error);
            stdfs::remove(shared::GetSaveFolder() / (name + ".json"), error);
        }
    }
}

}  // extern "C"

