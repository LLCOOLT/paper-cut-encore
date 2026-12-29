// For the tests: PCE_MODS_TEST names a file. Once it is there, each of its lines is done as the Mods page would, and it goes:
//
//   install PATH       what a drop on the window does
//   on|off|up|down ID  a mod's switch, and its place in the list
//   peek TARGET        a value of the game's tables, as the page's watch shows it
//   list
//
// The answers are lines "[mods] test" of the log.
#include <stdio.h>
#include <stdlib.h>

#include <filesystem>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "mod_manager.h"
#include "port/platform.h"
#include "shared/shared.h"

extern "C" int portModManagerTest(const char* what, const char* id, const char** why);

namespace {

namespace stdfs = std::filesystem;

void Update() {
    static const char* const s_Name = getenv("PCE_MODS_TEST");
    if (s_Name == nullptr) {
        return;
    }
    if (modmgr::poll()) {
        for (const modmgr::Result& result : modmgr::results()) {
            fprintf(stderr, "[mods] test: %s %s\n", result.ok ? "installed" : "refused", result.text.c_str());
        }
        modmgr::clearResults();
    }
    const stdfs::path file = stdfs::u8path(s_Name);
    std::error_code error;
    if (!stdfs::exists(file, error)) {
        return;
    }
    const std::vector<std::string> lines = pce::shared::ReadLines(file);
    stdfs::remove(file, error);
    for (const std::string& line : lines) {
        const size_t space = line.find(' ');
        const std::string what = line.substr(0, space), id = space != std::string::npos ? line.substr(space + 1) : "";
        if (what == "install") {
            modmgr::install(id);
            continue;
        }
        const char* why = "";
        const int isDone = portModManagerTest(what.c_str(), id.c_str(), &why);
        fprintf(stderr, "[mods] test: %s: %s %s\n", line.c_str(), isDone != 0 ? "done" : "refused", why);
    }
}
pce::features::EachFrame s_Frame(Update);

}  // namespace
