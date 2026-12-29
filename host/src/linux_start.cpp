// What a start on Linux found, in the player's folder as start_linux.txt; the one before it is kept as start_linux_last.txt.
// "Report a problem" puts both into its zip: a player whose game shows nothing can't tell which driver or session it was.
#include "linux_start.h"

#if defined(__linux__) && !defined(__ANDROID__)
#include <stdio.h>
#include <stdlib.h>
#include <sys/utsname.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>

#include "encore/version.h"

namespace stdfs = std::filesystem;

namespace {

std::mutex s_Mutex;
std::ofstream s_File;

std::string GetVariable(const char* name) {
    const char* const value = getenv(name);
    return value != nullptr ? value : "(unset)";
}

/** The first line of a file that begins with this, without it. */
std::string FindLine(const char* path, const std::string& start) {
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);) {
        if (line.compare(0, start.size(), start) == 0) {
            return line.substr(start.size());
        }
    }
    return "?";
}

/** The Vulkan drivers' descriptions, where the system's loader looks for them. */
std::string GetDrivers() {
    for (const char* name : {"VK_DRIVER_FILES", "VK_ICD_FILENAMES"}) {
        if (getenv(name) != nullptr) {
            return "set by the environment: " + GetVariable(name);
        }
    }
    std::stringstream folders((getenv("XDG_CONFIG_DIRS") != nullptr ? GetVariable("XDG_CONFIG_DIRS") : "") + ":/etc/xdg:/etc:" +
                              (getenv("XDG_DATA_DIRS") != nullptr ? GetVariable("XDG_DATA_DIRS") : "") + ":/usr/local/share:/usr/share");
    std::set<std::string> names;
    for (std::string folder; std::getline(folders, folder, ':');) {
        std::error_code error;
        for (stdfs::directory_iterator at(stdfs::path(folder) / "vulkan/icd.d", error), end; !folder.empty() && !error && at != end; at.increment(error)) {
            names.insert(at->path().filename().string());
        }
    }
    std::string text;
    for (const std::string& name : names) {
        text += (text.empty() ? "" : ", ") + name;
    }
    return text.empty() ? "none found (without one Vulkan can't start)" : text;
}

/** The graphics cards the system knows, by their makers' and models' numbers, and whether this player may use them. */
std::string GetCards() {
    std::string text;
    std::error_code error;
    for (stdfs::directory_iterator at("/dev/dri", error), end; !error && at != end; at.increment(error)) {
        const std::string name = at->path().filename().string();
        if (name.compare(0, 7, "renderD") != 0) {
            continue;
        }
        const std::string device = "/sys/class/drm/" + name + "/device/";
        const bool isOpen = std::ifstream(at->path()).is_open();
        text += (text.empty() ? "" : ", ") + name + " " + FindLine((device + "vendor").c_str(), "") + ":" + FindLine((device + "device").c_str(), "") +
                (isOpen ? "" : " (no access)");
    }
    return text.empty() ? "none in /dev/dri" : text;
}

}  // namespace

void pce_LinuxStartBegin(const std::string& folder) {
    std::error_code error;
    stdfs::create_directories(folder, error);
    const stdfs::path file = stdfs::path(folder) / "start_linux.txt";
    stdfs::rename(file, stdfs::path(folder) / "start_linux_last.txt", error);
    s_File.open(file);
    utsname system = {};
    uname(&system);
    const char* const package = getenv("APPIMAGE") != nullptr ? "AppImage" : stdfs::exists("/.flatpak-info", error) ? "Flatpak" : "folder";
    pce_LinuxStartSay(std::string("Paper Cut Encore " PCE_VERSION ", ") + package);
    pce_LinuxStartSay("system: " + FindLine("/etc/os-release", "PRETTY_NAME=") + ", " + system.sysname + " " + system.release + " " + system.machine);
    pce_LinuxStartSay("session: " + GetVariable("XDG_SESSION_TYPE") + ", desktop " + GetVariable("XDG_CURRENT_DESKTOP") + ", DISPLAY " +
                      GetVariable("DISPLAY") + ", WAYLAND_DISPLAY " + GetVariable("WAYLAND_DISPLAY") + ", SDL_VIDEO_DRIVER " + GetVariable("SDL_VIDEO_DRIVER"));
    pce_LinuxStartSay("graphics cards: " + GetCards());
    pce_LinuxStartSay("Vulkan drivers: " + GetDrivers());
}

void pce_LinuxStartSay(const std::string& text) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (s_File.is_open()) {
        s_File << text << std::endl;  // (written through: the next step may end the program)
    }
}
#else
void pce_LinuxStartBegin(const std::string&) {}
void pce_LinuxStartSay(const std::string&) {}
#endif
