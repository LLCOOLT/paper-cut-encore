#include <time.h>

#include <vector>

#include "disk.h"
#include "pcc/log.h"
#include "pcc/path.h"
#include "pcc/saves_folder.h"
#include "system.h"

namespace pcc {
namespace saves {
namespace {

const char* const MARKER = "portable.txt";

}  // namespace

std::string GetProgramFolder(const std::string& base, const std::string& appImage) {
    std::string path = appImage.empty() ? base : appImage;
    if (appImage.empty() && HasAppFolders()) {
        // .../Paper Cut.app/Contents/Resources/: the folder the .app is in
        const size_t at = path.find(".app/");
        if (at != std::string::npos) {
            path.resize(at + 4);
        }
    }
    return path.substr(0, path.find_last_of("/\\") + 1);
}

DataFolder FindDataFolder(const Places& places) {
    DataFolder found;
    if (!places.launcher.empty()) {
        found.source = SOURCE_LAUNCHER;
        found.data = JoinPath(places.launcher, "User");
        found.cache = JoinPath(places.launcher, "cache");
    } else if (!places.program.empty() && IsFile(JoinPath(places.program, MARKER))) {
        found.source = SOURCE_PORTABLE;
        found.isPortable = true;
        found.data = JoinPath(places.program, "User");
        found.cache = JoinPath(places.program, "Cache");
    } else {
        found.data = places.system;
        found.cache = places.systemCache;
    }
    if (!places.chosen.empty()) {
        found.source = SOURCE_CHOSEN;
        found.data = places.chosen;
    }
    if (!places.chosenCache.empty()) {
        found.cache = places.chosenCache;
    }
    MakeFolders(found.cache);
    found.isReady = !found.data.empty() && MakeFolders(found.data);
    return found;
}

bool MakePortable(const std::string& data, const std::string& program, const std::string& note, std::string* error) {
    const std::string user = JoinPath(program, "User"), part = JoinPath(program, "User.part");
    std::error_code code;
    if (program.empty() || Look(data) != THERE_FOLDER) {
        SetError(error, program.empty() ? "there is no folder beside the program" : "the data folder can't be read");
        return false;
    }
    if (std::filesystem::equivalent(ToPath(data), ToPath(user), code)) {
        return WriteWhole(JoinPath(program, MARKER), note, error);  // it is there already
    }
    std::vector<std::string> files;
    ListOptions options;
    options.hasFileLinks = false;
    options.skips = [&](const std::string& path) {
        // (a .tmp is a file being written whole while the game goes on, renamed over its own once done: that one is
        // copied, from before or after it. And the copies themselves, when the program is in the data folder)
        const std::string full = JoinPath(data, path);
        const auto is = [&](const std::string& folder) { return IsAtOrIn(full, folder) && IsAtOrIn(folder, full); };
        return EndsWith(path, ".tmp") || EndsWith(path, ".part") || is(user) || is(part);
    };
    bool ok = ListFiles(data, options, &files, error);
    if (ok && (!RemoveTree(part) || !MakeFolders(part))) {
        SetError(error, "the folder beside the program can't be written");
        ok = false;
    }
    for (const std::string& file : files) {
        if (!ok) {
            break;
        }
        std::string why = "its folder can't be made";
        const std::string to = JoinPath(part, file);
        if (!MakeFolders(GetFolder(to)) || !Copy(JoinPath(data, file), to, &why)) {
            SetError(error, "couldn't copy " + file + ": " + why);
            ok = false;
        }
    }
    // what was made portable before, and left: its saves are the only ones of that time
    std::string kept;
    if (ok && Look(user) != THERE_NOTHING) {
        std::vector<std::string> names;
        if (ListNames(user, &names, nullptr) && names.empty()) {
            ok = Remove(user);
        } else {
            const tm now = ToLocalTime(time(nullptr));
            char date[32];
            strftime(date, sizeof(date), "%Y-%m-%d %H.%M.%S", &now);
            kept = user + " " + date;
            for (int n = 2; Look(kept) != THERE_NOTHING; n++) {
                kept = user + " " + date + " (" + std::to_string(n) + ")";
            }
            ok = Rename(user, kept, error);
        }
    }
    if (ok && Rename(part, user, error)) {
        if (WriteWhole(JoinPath(program, MARKER), note, error)) {
            Log("[saves] portable from the next start: %d files copied to %s", int(files.size()), user.c_str());
            return true;
        }
        Rename(user, part, nullptr);
    }
    if (!kept.empty() && Look(user) == THERE_NOTHING) {
        Rename(kept, user, nullptr);
    }
    RemoveTree(part);
    return false;
}

bool LeavePortable(const std::string& program, std::string* error) {
    if (!Remove(JoinPath(program, MARKER))) {
        SetError(error, "portable.txt can't be removed");
        return false;
    }
    return true;
}

}  // namespace saves
}  // namespace pcc
