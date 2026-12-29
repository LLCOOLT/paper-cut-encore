// A test of the links themselves: $PCE_LINK_CHECK is a file with a line for each step, "pm64 PATH", "spm PATH", "ss PATH" or
// "gc PATH" to link one and "pm64 -" to unlink it. What each answers is printed, and the file is renamed to PATH.done: one that is
// put there later is taken by the running game too. Nothing without it.
#include <stdio.h>
#include <stdlib.h>

#include <fstream>
#include <string>

#include "framework/kit.h"
#include "linked_gamecube.h"
#include "port/pm64.h"
#include "port/spm.h"
#include "port/sticker_star.h"

namespace linked {
namespace {

void Take(const std::string& game, const std::string& path) {
    char why[512] = "";
    std::string error;
    const bool isUnlink = path == "-";
    if (game == "pm64") {
        isUnlink ? portPm64Unlink() : static_cast<void>(portPm64LinkFile(path.c_str(), why, sizeof(why)));
    } else if (game == "spm") {
        isUnlink ? portSpmUnlink() : static_cast<void>(portSpmLinkPath(path.c_str(), why, sizeof(why)));
    } else if (game == "ss") {
        isUnlink ? portSsUnlink() : static_cast<void>(portSsLinkPath(path.c_str(), why, sizeof(why)));
    } else if (game == "gc") {
        isUnlink ? UnlinkGameCube() : static_cast<void>(LinkGameCube(path, &error));
    }
    printf("[link check] %s %s: %s%s | now pm64 %d, spm %d, ss %d, gc %d\n", game.c_str(), path.c_str(), why, error.c_str(), portPm64Linked() != PM64_NONE,
           portSpmLinked() != 0, portSsLinked() != 0, GetGameCubeTracks());
    fflush(stdout);
}

pce::features::EachFrame s_Frame([] {
    static const char* const s_Steps = getenv("PCE_LINK_CHECK");
    static int s_Tick = 0;
    if (s_Steps == nullptr || s_Tick++ % 60 != 0) {
        return;
    }
    const std::string done = std::string(s_Steps) + ".done";
    remove(done.c_str());
    if (rename(s_Steps, done.c_str()) != 0) {
        return;
    }
    std::ifstream file(done);
    for (std::string line; std::getline(file, line);) {
        const size_t space = line.find(' ');
        if (space != std::string::npos) {
            Take(line.substr(0, space), line.substr(space + 1));
        }
    }
});

}  // namespace
}  // namespace linked
