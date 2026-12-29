// A mod's scripts: "scripts/ROOM.as" is run each time Mario comes into the room, and "scripts/all.as" in every room. They are
// written in the language of the game's own scripts and call what those call, so they can talk, move people and wait. A script
// ends with the room.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "../framework/mode.h"
#include "../shared/shared.h"
#include "as/context.h"
#include "as/manager.h"
#include "encore/features.h"
#include "mods.h"
#include "pouch/pouch.h"
#include "scripts.h"
#include "wld/fld/manager.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

constexpr uintmax_t LARGEST_SCRIPT = 512 * 1024;
// The game keeps a script's path in 0x80 letters.
constexpr size_t LONGEST_NAME = 40;

std::vector<as::ScriptHandle> s_Running;

/** A name for the script engine: letters and digits, and no two alike in one room. */
std::string MakeName(const std::string& room, const std::string& mod, size_t index) {
    std::string name = room + "_" + std::to_string(index) + "_";
    for (const char c : mod.substr(0, LONGEST_NAME)) {
        name += isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(tolower(c)) : '_';
    }
    return name;
}

void Run(const Mod& mod, const stdfs::path& file, const std::string& name) {
    std::error_code error;
    const uintmax_t size = stdfs::file_size(file, error);
    if (error || size == 0 || size > LARGEST_SCRIPT) {
        fprintf(stderr, "[mods] %s: the script %s is empty or too large\n", mod.name.c_str(), file.filename().u8string().c_str());
        return;
    }
    const std::string path = "script/mods/" + name + ".as";
    AddMadeFile(path, file);
    const as::ScriptHandle script = as::g_Manager->openScriptNow(("contents:/" + path).c_str(), true, false);
    if (script.get() == nullptr) {
        fprintf(stderr, "[mods] %s: the script %s can't be read\n", mod.name.c_str(), file.filename().u8string().c_str());
        return;
    }
    s_Running.push_back(script);
    // The engine writes the lines with mistakes into the log.
    if (!as::g_Manager->buildScript(script, true) || as::g_Manager->findFunction(script.get(), "void main()", nullptr, true) == nullptr) {
        fprintf(stderr, "[mods] %s: the script %s has mistakes or no \"void main()\"\n", mod.name.c_str(),
                file.filename().u8string().c_str());
        return;
    }
    as::g_Manager->executeContext(as::g_Manager->createContext(name.c_str(), script, "void main()", 0, 0, as::CONTEXT_MAIN_THREAD));
    fprintf(stderr, "[mods] %s: the script %s runs\n", mod.name.c_str(), file.filename().u8string().c_str());
}

void Stop() {
    for (const as::ScriptHandle& script : s_Running) {
        as::g_Manager->stopScript(script, false);
        as::g_Manager->releaseScript(script);
    }
    s_Running.clear();
}

}  // namespace

void UpdateScripts() {
    static bool s_IsStarted = false;
    const bool isInRoom = shared::IsInGame() && wld::fld::g_Manager->m_MapLoaded && !wld::fld::g_Manager->m_SceneMap;
    if (!isInRoom || features::IsModeOn()) {
        if (s_IsStarted) {
            Stop();
        }
        s_IsStarted = false;
        return;
    }
    if (s_IsStarted) {
        return;
    }
    s_IsStarted = true;
    const std::string room = pouch::g_PouchData->mapName.c_str();
    size_t index = 0;
    for (const Mod& mod : GetMods()) {
        for (const std::string& name : {room, std::string("all")}) {
            const stdfs::path file = mod.folder / "scripts" / (name + ".as");
            std::error_code error;
            if (mod.isOn && stdfs::is_regular_file(file, error)) {
                Run(mod, file, MakeName(name, mod.name, index++));
            }
        }
    }
}

}  // namespace mods
}  // namespace pce
