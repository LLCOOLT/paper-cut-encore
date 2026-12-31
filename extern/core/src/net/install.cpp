// A downloaded release put in place.
//
//   STAGE/new/...   the release's files, unpacked (its one top folder dropped), for the next start
//   STAGE/ready     the version, once new/ is complete
//   STAGE/moving    the list of the moves under way, for the next start to finish after a power cut
//   STAGE/old/...   what they replaced, removed at the start after
//   STAGE/lock      held by the program that moves them
//
// The running program can't overwrite itself on Windows, but it can be moved aside: at the next start, before anything
// else, each of new/'s entries takes the place of the install's own of that name, which goes to old/. A move that fails
// puts back the ones done, and moves cut off are gone on with, so the install isn't one version in half and another in the
// other. Where an entry is says how far its move got: still in new/, not moved yet; gone from there, in place. A file
// that is replaced is never missing where the disk has hard links: the program that finishes the moves is one of them.
//
// The list is Paper Cut's own (port/update_moves.h): what either wrote, the other can finish.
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
const char* const NOT_FINISHED = "the last update isn't finished";
const char* const LIST_KIND = "papercut-update 1";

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
    // (on the disk before the version is marked as ready: a power cut would leave empty files to be moved in)
    if (!WriteFile(to, bytes.data(), bytes.size(), SYNC, &error)) {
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
    if (Exists(JoinPath(install.stage, "moving"))) {  // (what it still needs is in new/ and old/)
        return SetWhy(why, NOT_FINISHED);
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
        return (ReadFile(from, &bytes) && WriteFile(to, bytes.data(), bytes.size(), SYNC)) ||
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

/** An entry of STAGE/new and its three places. */
struct Step {
    std::string name;
    bool hadOld = false;  // the install has one of that name
    std::string from, to, aside;
};

struct Moves {
    std::string version, was, old;  // the new version, the one that made the list, the folder in STAGE for what is replaced
    std::vector<Step> steps;
};

void SetPlaces(const Install& install, Moves* moves) {
    for (Step& step : moves->steps) {
        step.from = JoinPath(JoinPath(install.stage, "new"), step.name);
        step.to = install.isApp ? install.root : JoinPath(install.root, step.name);
        step.aside = JoinPath(JoinPath(install.stage, moves->old), step.name);
    }
}

bool WriteMoves(const std::string& path, const Moves& moves) {
    std::string text = std::string(LIST_KIND) + "\n" + moves.version + "\n" + moves.was + "\n" + moves.old + "\n";
    for (const Step& step : moves.steps) {
        text += std::string(step.hadOld ? "1" : "0") + " 0 " + step.name + "\n";
    }
    return WriteFile(path, text + "end\n");
}

/** False: it isn't a whole list. Nothing has moved then: it is on the disk before the first move. */
bool ReadMoves(const std::string& path, Moves* moves) {
    std::vector<uint8_t> bytes;
    ReadFile(path, &bytes, 1 << 20);
    std::vector<std::string> lines(1);
    for (const uint8_t byte : bytes) {
        if (byte == '\n') {
            lines.emplace_back();
        } else {
            lines.back() += char(byte);
        }
    }
    if (lines.size() < 7 || lines[0] != LIST_KIND || lines[lines.size() - 2] != "end") {
        return false;
    }
    moves->version = lines[1];
    moves->was = lines[2];
    moves->old = lines[3];
    for (size_t i = 4; i < lines.size() - 2; i++) {
        const size_t space = lines[i].find(' ', 2);
        Step step;
        step.hadOld = lines[i][0] == '1';
        step.name = space == std::string::npos ? std::string() : lines[i].substr(space + 1);
        if (!IsPathInside(step.name) || step.name.find_first_of("/\\") != std::string::npos) {
            return false;
        }
        moves->steps.push_back(step);
    }
    return IsPathInside(moves->old);
}

bool IsPlainFile(const std::string& path) {
    std::error_code error;
    return std::filesystem::symlink_status(ToPath(path), error).type() == std::filesystem::file_type::regular;
}

/** Two names of one file. */
bool IsSameFile(const std::string& a, const std::string& b) {
    std::error_code error;
    return IsPlainFile(a) && IsPlainFile(b) && std::filesystem::equivalent(ToPath(a), ToPath(b), error) && !error;
}

/** Frees a name: removed, or renamed where Windows doesn't let a program that runs be removed. */
bool FreeName(const std::string& path) {
    std::string ignored;
    return RemoveFile(path) || Move(path, path + "~", &ignored);
}

/** `in` put at `at`, and what is there at `out`, a name nothing has. False: as it was. */
bool Exchange(const std::string& in, const std::string& at, const std::string& out, std::string* why) {
    std::string ignored;
    if (IsPlainFile(in) && IsPlainFile(at)) {
        std::error_code error;
        std::filesystem::create_hard_link(ToPath(at), ToPath(out), error);
        if (!error) {  // a second name for the old one, then its first name taken over in one step
            if (Move(in, at, why)) {
                return true;
            }
            if (!FreeName(out)) {
                return false;
            }
        }
    } else if (SwapNames(in, at)) {
        if (Move(in, out, why)) {
            return true;
        }
        SwapNames(in, at);
        return false;
    }
    if (!Move(at, out, why)) {
        return false;
    }
    if (Move(in, at, why)) {
        return true;
    }
    Move(out, at, &ignored);
    return false;
}

/** The entry in place, from wherever it is. `moved`: true when that took a move. */
bool Place(const Step& step, bool* moved, std::string* why) {
    if (!Exists(step.from)) {
        // in place already; or the new one is lost (a virus scanner took it), and what stands there is the old one
        return (Exists(step.to) && (!step.hadOld || Exists(step.aside))) || SetWhy(why, "it is gone");
    }
    *moved = true;
    if (!Exists(step.to)) {
        return Move(step.from, step.to, why);
    }
    std::string aside = step.aside;
    if (IsSameFile(aside, step.to)) {  // cut off between the two steps of Exchange
        FreeName(aside);
    } else if (Exists(aside)) {  // something has the name again: a package unpacked over it by hand
        aside += "~";
    }
    return Exchange(step.from, step.to, aside, why);
}

/** The entry as it was before. */
bool TakeBack(const Step& step, std::string* why) {
    const bool isPlaced = !Exists(step.from) && Exists(step.to);
    if (!Exists(step.aside)) {
        return step.hadOld || !isPlaced || Move(step.to, step.from, why);
    }
    if (isPlaced) {
        // (the old one goes back even when the new one can't be moved away: a file takes its place)
        return Exchange(step.aside, step.to, step.from, why) || Move(step.aside, step.to, why);
    }
    return !Exists(step.to) ? Move(step.aside, step.to, why)
                            : IsSameFile(step.aside, step.to) || Exchange(step.aside, step.to, step.aside + "~", why);
}

/** Every entry in place, or every one as it was. `isWhole`: false when neither could be. */
bool Run(const Moves& moves, bool* moved, bool* isWhole) {
    std::string why;
    *isWhole = true;
    for (const Step& step : moves.steps) {
        if (Place(step, moved, &why)) {
            continue;
        }
        Log("[update] can't move %s into place: %s", step.to.c_str(), why.c_str());
        for (size_t i = moves.steps.size(); i-- > 0;) {
            if (!TakeBack(moves.steps[i], &why)) {
                Log("[update] can't put %s back: %s", moves.steps[i].to.c_str(), why.c_str());
                *isWhole = false;
            }
        }
        return false;
    }
    return true;
}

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
    if (install.root.empty() || install.stage.empty() || IsLauncherStarted() || !Exists(install.stage)) {
        return APPLIED_NONE;
    }
    const FileLock lock(JoinPath(install.stage, "lock"));
    if (!lock.IsHeld()) {
        return APPLIED_NONE;  // another copy of the game is at it, or the folder can't be written
    }
    const std::string folder = JoinPath(install.stage, "new"), moving = JoinPath(install.stage, "moving");
    Moves moves;
    bool moved = false, isWhole = true;
    if (Exists(moving)) {  // cut off
        if (!ReadMoves(moving, &moves)) {
            RemoveFile(moving);
        } else if (IsNewer(install.version, moves.version)) {  // (unpacked over the install by hand since)
            Log("[update] %s was being put in place: this one is newer, and stays", moves.version.c_str());
            RemoveFile(moving);
            RemoveFile(JoinPath(install.stage, "ready"));
        } else {
            *version = moves.version;
            SetPlaces(install, &moves);
            const bool ok = Run(moves, &moved, &isWhole);
            Log("[update] %s was cut off: %s", version->c_str(),
                ok ? "finished" : isWhole ? "the version before is back" : "tried again at the next start");
            if (!isWhole) {
                return APPLIED_FAILED;
            }
            RemoveFile(JoinPath(install.stage, "ready"));
            if (!RemoveFile(moving)) {
                return ok && moved ? APPLIED_DONE : APPLIED_FAILED;
            }
            if (!ok) {
                version->clear();  // (the program that runs may be the new one all the same)
            }
            if (!ok || moved) {
                RemoveTree(folder);
                return APPLIED_DONE;
            }
        }
        RemoveTree(folder);
    }
    for (const std::string& name : ListFolder(install.stage)) {
        if (name == "old" || name.compare(0, 5, "old (") == 0) {
            RemoveTree(JoinPath(install.stage, name));  // the last update's (on Windows, once that program has ended)
        }
    }
    *version = GetStaged(install);
    if (version->empty()) {
        return APPLIED_NONE;
    }
    moves = Moves();
    moves.version = *version;
    moves.old = "old";
    for (int i = 2; Exists(JoinPath(install.stage, moves.old)); i++) {
        moves.old = "old (" + std::to_string(i) + ")";
    }
    moves.was = install.version.empty() ? "?" : install.version;
    for (const std::string& name : ListFolder(folder)) {
        // (of an app's package the app alone: the notes beside it stay out of the folder for apps)
        if (!install.isApp || (name.size() > 4 && name.compare(name.size() - 4, 4, ".app") == 0 && moves.steps.empty())) {
            Step step;
            step.name = name;
            moves.steps.push_back(step);
        }
    }
    SetPlaces(install, &moves);
    for (size_t i = moves.steps.size(); i-- > 0;) {
        const std::string to = moves.steps[i].to;
        if (IsSamePath(to, install.stage) || HoldsPlayersFolder(install, to)) {
            Log("[update] %s left as it is (the update's or the player's folder)", to.c_str());
            moves.steps.erase(moves.steps.begin() + long(i));
        } else {
            moves.steps[i].hadOld = Exists(to);
        }
    }
    const bool isListed = !moves.steps.empty() && MakeFolder(JoinPath(install.stage, moves.old)) && WriteMoves(moving, moves);
    // Tried once: a failure isn't tried at every start. (Were it to stay, nothing is begun: each start would do it again.)
    if (!RemoveFile(JoinPath(install.stage, "ready"))) {
        RemoveFile(moving);
        return APPLIED_FAILED;
    }
    if (isListed && Run(moves, &moved, &isWhole)) {
        RemoveFile(moving);
        RemoveTree(folder);
        Log("[update] %s is in place (%d entries)", version->c_str(), int(moves.steps.size()));
        return APPLIED_DONE;
    }
    if (isWhole) {
        RemoveFile(moving);
    }
    Log("[update] %s was not installed; this version goes on", version->c_str());
    return APPLIED_FAILED;
}

}  // namespace update
}  // namespace pcc
