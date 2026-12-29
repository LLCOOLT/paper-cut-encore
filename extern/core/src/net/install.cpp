// A downloaded release put in place.
//
//   STAGE/new/...   the release's files, unpacked (its one top folder dropped), for the next start
//   STAGE/ready     the version, once new/ is complete
//   STAGE/old/...   what they replaced, removed at the start after
//
// The running program can't overwrite itself on Windows, but it can be moved aside: at the next start, before anything
// else, each of new/'s entries takes the place of the install's own of that name, which goes to old/. A move that fails
// puts back the ones done, so the install isn't one version in half and another in the other.
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <new>

#include "files.h"
#include "pcc/file.h"
#include "pcc/json.h"
#include "pcc/log.h"
#include "pcc/path.h"
#include "pcc/update.h"
#include "system.h"
#include "zip.h"

namespace pcc {
namespace update {
namespace {

const unsigned MODE_KIND = 0170000, MODE_LINK = 0120000, MODE_RIGHTS = 0777;

const char* const NO_INSTALL = "this isn't a release's install";
const char* const NO_ROOM = "can't write beside the install";
const char* const NO_MEMORY = "out of memory";

bool SetWhy(std::string* why, const std::string& text) {
    *why = text;
    return false;
}

std::string ReadLine(const std::string& path) {
    std::vector<uint8_t> bytes;
    ReadFile(path, &bytes, 4096);
    std::string text(bytes.begin(), bytes.end());
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

void SetRights(const std::string& path, unsigned mode) {
    if (!IsWindows() && (mode & MODE_RIGHTS) != 0) {
        std::error_code ignored;
        std::filesystem::permissions(ToPath(path), std::filesystem::perms(mode & MODE_RIGHTS), ignored);
    }
}

/** Whether a link in the file `name` stays in the package: relative, and with no more ".." than folders above it. */
bool IsLinkInside(const std::string& name, const std::string& target) {
    if (target.empty() || target[0] == '/') {
        return false;
    }
    long depth = long(std::count(name.begin(), name.end(), '/'));
    for (size_t at = 0; at <= target.size();) {
        const size_t end = std::min(target.find('/', at), target.size());
        const std::string part = target.substr(at, end - at);
        depth += part == ".." ? -1 : part.empty() || part == "." ? 0 : 1;
        if (depth < 0) {
            return false;
        }
        at = end + 1;
    }
    return true;
}

bool MakeLink(const std::string& target, const std::string& path) {
    std::error_code error;
    MakeFolder(GetParent(path));
    std::filesystem::create_symlink(ToPath(target), ToPath(path), error);
    return !error;
}

/** The zip's one top folder ("mygame-0.3.0-windows-x64/"), which is dropped; empty: it has none. */
std::string GetTopFolder(const std::vector<ZipEntry>& entries) {
    std::string top;
    for (const ZipEntry& entry : entries) {
        const size_t slash = entry.name.find('/');
        const std::string first = slash == std::string::npos ? "" : entry.name.substr(0, slash + 1);
        if (first.empty() || (!top.empty() && first != top)) {
            return std::string();
        }
        top = first;
    }
    return top;
}

/** Unpacks the entry to STAGE/new/NAME. */
bool Unpack(std::istream& zip, const ZipEntry& entry, const std::string& name, const std::string& to, std::string* why) {
    std::vector<uint8_t> bytes;
    if (!ReadZipEntry(zip, entry, &bytes, why)) {
        return false;
    }
    if (!IsWindows() && (entry.GetMode() & MODE_KIND) == MODE_LINK) {  // (a macOS framework's), its target the contents
        const std::string target(bytes.begin(), bytes.end());
        return (IsLinkInside(name, target) && MakeLink(target, to)) || SetWhy(why, "a link in the zip can't be made");
    }
    MakeFolder(GetParent(to));
    std::string error;
    // (WriteFile checks the close: on a full disk only that fails, and a file cut short would move into the install)
    if (!WriteFile(to, bytes.data(), bytes.size(), NO_SYNC, &error)) {
        return SetWhy(why, std::string(NO_ROOM) + " (" + error + ")");
    }
    SetRights(to, entry.GetMode());
    return true;
}

/** What Stage and StageDelta have in common: `fill` puts the files into STAGE/new. */
template <typename Fill>
bool FillStage(const std::string& zipPath, const std::string& version, const Install& install, std::string* why,
               const Fill& fill) {
    if (install.root.empty() || install.stage.empty()) {
        return SetWhy(why, NO_INSTALL);
    }
    const std::string ready = JoinPath(install.stage, "ready"), folder = JoinPath(install.stage, "new");
    RemoveFile(ready);
    RemoveTree(folder);
    bool ok = false;
    try {
        std::ifstream zip(ToPath(zipPath), std::ios::binary);
        std::vector<ZipEntry> entries;
        if (!zip) {
            SetWhy(why, "the download can't be read");
        } else {
            ok = ReadZipEntries(zip, &entries, why) && fill(zip, entries, GetTopFolder(entries).size(), folder);
        }
    } catch (const std::bad_alloc&) {
        ok = SetWhy(why, NO_MEMORY);
    } catch (const std::exception&) {
        ok = SetWhy(why, "a file has a name that can't be used here");
    }
    if (ok && !WriteFile(ready, version)) {
        ok = SetWhy(why, NO_ROOM);
    }
    if (!ok) {
        RemoveTree(folder);
    }
    return ok;
}

bool IsSum(const std::string& text) {
    return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}

/** The install's own file for the package's `path`; empty: it isn't installed. */
std::string GetLocalPath(const Install& install, const std::string& path) {
    if (!install.isApp) {
        return JoinPath(install.root, path);
    }
    // the app stands for the package's "NAME.app", whatever the player named it; the notes beside it aren't installed
    const size_t at = path.find(".app/");
    return at == std::string::npos || path.find('/') != at + 4 ? std::string() : install.root + path.substr(at + 4);
}

/** The install's file, or link, copied to `to`. */
bool Keep(const std::string& from, const std::string& link, const std::string& path, const std::string& to, std::string* why) {
    if (link.empty()) {
        std::vector<uint8_t> bytes;
        MakeFolder(GetParent(to));
        return (ReadFile(from, &bytes) && WriteFile(to, bytes.data(), bytes.size(), NO_SYNC)) ||
               SetWhy(why, "a file the update keeps isn't here: " + path);
    }
    if (IsWindows()) {
        return SetWhy(why, "the release's file list has a link");
    }
    std::error_code error;
    const bool isSame = std::filesystem::read_symlink(ToPath(from), error) == ToPath(link) && !error;
    return (isSame && MakeLink(link, to)) || SetWhy(why, "a file here isn't the one the update expects: " + path);
}

/** Whether `path` is one of the player's folders or holds one. */
bool HoldsPlayersFolder(const Install& install, const std::string& path) {
    for (const std::string& folder : install.keeps) {
        for (std::string at = TrimEnd(folder); !at.empty() && at != GetParent(at); at = GetParent(at)) {
            if (IsSamePath(at, path)) {
                return true;
            }
        }
    }
    return false;
}

struct Step {
    std::string name;  // in STAGE/new
    std::string to;
    bool isDone = false, hadOld = false;
};

}  // namespace

Install GetInstall(const std::string& name) {
    Install install;
    install.program = GetProgramPath();
    if (install.program.empty()) {
        return install;
    }
    install.root = GetParent(install.program);
    if (GetPlatform().compare(0, 5, "macos") == 0) {
        const size_t at = install.root.rfind(".app/Contents");
        install.isApp = at != std::string::npos;
        install.root = install.isApp ? install.root.substr(0, at + 4) : std::string();
        install.stage = install.isApp ? GetParent(install.root) + "/." + name + "-update" : std::string();
    } else {
        install.stage = JoinPath(install.root, "update");
    }
    return install;
}

bool IsLauncherStarted() {
    const char* value = getenv("RECOMPLAUNCHER");
    return value != nullptr && strcmp(value, "1") == 0;
}

Way GetWay(const Install& install, const std::string& file, std::string* why) {
    std::string ignored;
    why = why != nullptr ? why : &ignored;
    why->clear();
    const std::string platform = GetPlatform();
    if (platform.empty()) {
        *why = "the browser build is always the newest";
        return WAY_ELSEWHERE;
    }
    if (platform == "ios") {
        return WAY_ALTSTORE;  // an app can't install itself there
    }
    // (first: its Flatpak has a /.flatpak-info too, and its Linux installs are unpacked AppImages, without $APPIMAGE)
    if (IsLauncherStarted()) {
        *why = "RecompLauncher installs and updates it";
        return WAY_LAUNCHER;
    }
    if (platform.compare(0, 7, "android") == 0) {
        return WAY_ANDROID;
    }
    if (platform.compare(0, 5, "linux") == 0) {
        if (Exists("/.flatpak-info")) {
            return WAY_FLATPAK;
        }
        if (getenv("APPIMAGE") != nullptr) {
            return WAY_APPIMAGE;
        }
    }
    if (install.root.empty() || (!install.isApp && !Exists(JoinPath(install.root, file + (IsWindows() ? ".exe" : ""))))) {
        *why = NO_INSTALL;
        return WAY_ELSEWHERE;
    }
    const std::string probe = JoinPath(install.stage, "probe");
    if (!MakeFolder(install.stage) || !WriteFile(probe, "ok")) {
        *why = "the install's folder can't be written";
        return WAY_ELSEWHERE;
    }
    RemoveFile(probe);
    return WAY_INSTALL;
}

bool Stage(const std::string& zipPath, const std::string& version, const Install& install, std::string* why) {
    return FillStage(zipPath, version, install, why,
                     [&](std::istream& zip, const std::vector<ZipEntry>& entries, size_t top, const std::string& folder) {
                         int files = 0;
                         for (const ZipEntry& entry : entries) {
                             const std::string name = entry.name.substr(top);
                             if (name.empty() || name.back() == '/') {
                                 continue;  // a folder: made with its files
                             }
                             if (!IsPathInside(name)) {
                                 return SetWhy(why, "the zip has a file outside its folder");
                             }
                             if (!Unpack(zip, entry, name, JoinPath(folder, name), why)) {
                                 return false;
                             }
                             files++;
                         }
                         return files > 0 || SetWhy(why, "the zip is empty");
                     });
}

bool StageDelta(const std::string& manifest, const std::string& deltaZip, const std::string& version,
                const Install& install, DeltaCounts* counts, std::string* why) {
    *counts = DeltaCounts();
    json::Json root;
    std::string error;
    if (!json::Parse(manifest, &root, &error) || root.type != json::Json::Object) {
        return SetWhy(why, "the release's file list can't be read");
    }
    const json::Json* format = root.Get("format");
    const json::Json* files = root.Get("files");
    if (format == nullptr || format->type != json::Json::Number || format->n != 1 || files == nullptr ||
        files->type != json::Json::Array || files->items.empty() || root.GetString("version") != version) {
        return SetWhy(why, "the release's file list is of another kind");
    }
    const auto fill = [&](std::istream& zip, const std::vector<ZipEntry>& entries, size_t top, const std::string& folder) {
        std::map<std::string, const ZipEntry*> delta;  // by their path in the package
        for (const ZipEntry& entry : entries) {
            delta[entry.name.substr(top)] = &entry;
        }
        for (const json::Json& file : files->items) {
            const std::string path = file.GetString("path"), sum = file.GetString("sha256"), link = file.GetString("link");
            if (!IsPathInside(path) || (link.empty() ? !IsSum(sum) : !IsLinkInside(path, link))) {
                return SetWhy(why, "the release's file list names a file outside its folder");
            }
            const std::string from = GetLocalPath(install, path), to = JoinPath(folder, path);
            if (from.empty()) {
                continue;
            }
            const auto entry = delta.find(path);
            if (entry != delta.end()) {
                if (!Unpack(zip, *entry->second, path, to, why)) {
                    return false;
                }
                counts->fromDelta++;
            } else {
                if (!Keep(from, link, path, to, why)) {
                    return false;
                }
                counts->kept++;
            }
            if (!link.empty()) {
                continue;
            }
            // every file, kept or downloaded, as the release has it: a kept file changed here, or a delta that isn't
            // this release's, stops it
            if (GetFileSum(to) != sum) {
                return SetWhy(why, "a file doesn't match the release's list: " + path);
            }
            const json::Json* mode = file.Get("mode");
            if (mode != nullptr && mode->type == json::Json::Number && mode->n > 0 && mode->n <= MODE_RIGHTS) {
                SetRights(to, unsigned(mode->n));
            }
        }
        return counts->fromDelta + counts->kept > 0 || SetWhy(why, "the release's file list is empty");
    };
    return FillStage(deltaZip, version, install, why, fill);
}

std::string GetStaged(const Install& install) {
    return install.stage.empty() ? std::string() : ReadLine(JoinPath(install.stage, "ready"));
}

Applied ApplyStaged(const Install& install, std::string* version) {
    version->clear();
    if (install.root.empty() || install.stage.empty() || IsLauncherStarted()) {
        return APPLIED_NONE;
    }
    const std::string folder = JoinPath(install.stage, "new"), old = JoinPath(install.stage, "old");
    RemoveTree(old);  // the last update's (on Windows, once that program has ended)
    *version = GetStaged(install);
    if (version->empty()) {
        return APPLIED_NONE;
    }
    // Tried once: a failure isn't tried at every start. (Were it to stay, nothing is begun: each start would do it again.)
    if (!RemoveFile(JoinPath(install.stage, "ready"))) {
        return APPLIED_FAILED;
    }
    std::vector<Step> steps;
    for (const std::string& name : ListFolder(folder)) {
        Step step;
        step.name = name;
        step.to = JoinPath(install.root, name);
        if (install.isApp) {
            // the app alone (the notes beside it stay out of the folder for apps), at the path it has here
            if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".app") != 0) {
                continue;
            }
            step.to = install.root;
        }
        steps.push_back(step);
    }
    bool ok = !steps.empty();
    std::string why;
    MakeFolder(old);
    for (Step& step : steps) {
        if (IsSamePath(step.to, install.stage) || HoldsPlayersFolder(install, step.to)) {
            Log("[update] %s left as it is (the update's or the player's folder)", step.to.c_str());
            continue;
        }
        const std::string aside = JoinPath(old, step.name);
        step.hadOld = Exists(step.to);
        if (step.hadOld && !Move(step.to, aside, &why)) {
            Log("[update] can't move %s aside: %s", step.to.c_str(), why.c_str());
            ok = false;
            break;
        }
        if (!Move(JoinPath(folder, step.name), step.to, &why)) {
            Log("[update] can't move %s into place: %s", step.name.c_str(), why.c_str());
            if (step.hadOld && !Move(aside, step.to, &why)) {
                Log("[update] can't put %s back: %s", step.to.c_str(), why.c_str());
            }
            ok = false;
            break;
        }
        step.isDone = true;
    }
    if (ok) {
        RemoveTree(folder);
        Log("[update] %s is in place (%d entries)", version->c_str(), int(steps.size()));
        return APPLIED_DONE;
    }
    // put back what was moved: the install stays the version it was
    for (size_t i = steps.size(); i-- > 0;) {
        const Step& step = steps[i];
        if (!step.isDone) {
            continue;
        }
        // (the old one goes back even when the new one can't be moved away: a file takes its place)
        const bool isAway = Move(step.to, JoinPath(folder, step.name), &why);
        if (step.hadOld ? !Move(JoinPath(old, step.name), step.to, &why) : !isAway) {
            Log("[update] can't put %s back: %s", step.to.c_str(), why.c_str());
        }
    }
    Log("[update] %s was not installed; this version goes on", version->c_str());
    return APPLIED_FAILED;
}

}  // namespace update
}  // namespace pcc
