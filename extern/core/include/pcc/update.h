#pragma once
// A game's updates: the newest release asked for, its package for this system downloaded, checked and put in place.
//
// The release list is GitHub's "latest release" JSON: tag_name, html_url, body, and assets with name and
// browser_download_url. Only the game's own package is taken, only from the address its releases are under, and only
// when its SHA-256 is the one the release lists, in its notes or in a SHA256SUMS*.txt.
//
// That sum is the release's own: it catches a damaged download, not a release made by someone who holds the account.
// Releases carry no signature yet, so a game should not install updates unasked unless the player turned that on.
//
// How an update goes in:
//   1. Check, at the start or when the player asks.
//   2. Download, when the player asks: the new version's files are put together beside the install.
//   3. ApplyStaged, the first thing in main at the next start: they are moved into place. Then the game starts
//      Install::program again and ends.
// Android and iOS install an app themselves: DownloadPackage gets the APK for Android's installer.
//
// Check and the downloads block: call them on a thread of their own.

#include <stdint.h>

#include <atomic>
#include <string>
#include <vector>

#include "pcc/http.h"

namespace pcc {
namespace update {

/** This system as the packages' names have it: "windows-x64", "windows-arm64", "linux-x64", "linux-arm64",
 *  "macos-universal", "android-arm64", "android-x86_64" or "ios"; empty in a browser. */
std::string GetPlatform();

/** The game that is updated. */
struct Program {
    std::string title;    // in log lines: "My Game"
    std::string name;     // its packages' names start with it: "mygame"
    std::string version;  // of this build: "1.2.3"; anything else ("dev") sees no release as newer
    std::string feed;     // the address of the newest release's JSON
    /** What the address of every file of a release starts with: "https://github.com/OWNER/NAME/releases/download/". */
    std::string downloads;
    std::string agent;                      // the name for the servers
    std::string platform = GetPlatform();
    uint64_t maxBytes = 200ull << 20;       // of a package
    /** The feed is a test's, on this computer (http://127.0.0.1 or localhost): files may come from there too, and a
     *  build without a version sees any release. */
    bool isTest = false;
};

/** "1.2.3" or "v1.2.3" in numbers; "1.2" is 1.2.0, and what follows a "-" doesn't count. False for anything else. */
bool ParseVersion(const std::string& text, int numbers[3]);
/** Whether `latest` is a later version than `current`; false when either isn't a version. */
bool IsNewer(const std::string& latest, const std::string& current);

/** The release file of `program` for its platform: "NAME-1.2.3-windows-x64.zip", "NAME-1.2.3-android-arm64.apk",
 *  "NAME-1.2.3-ios-unsigned.ipa". */
std::string GetPackageName(const Program& program, const std::string& version);
/** For a smaller download, "NAME-1.2.3-windows-x64.manifest.json": every file of the package with its SHA-256. */
std::string GetManifestName(const Program& program, const std::string& version);
/** And "NAME-1.2.3-windows-x64-from-1.2.2.zip": only the files that changed since `from`. */
std::string GetDeltaName(const Program& program, const std::string& version, const std::string& from);

struct Release {
    std::string version;  // without a "v"
    std::string page;     // where the player reads about it
    std::string notes;
    std::string packageUrl;  // empty: it has none for this platform, the page is all there is
    std::string manifestUrl, deltaUrl;
    std::vector<std::string> sumUrls;
};

enum Found {
    FOUND_NEWER,
    FOUND_NONE,   // this is the newest
    FOUND_ERROR,  // no answer, or not a release
};

/** Asks `program.feed`. A failure is no reason to bother the player: `why`, for the log, says what it was. */
Found Check(const Program& program, Release* release, std::string* why);
/** The same with the JSON, `text`, at hand. */
Found ReadRelease(const Program& program, const std::string& text, Release* release, std::string* why);

/** The sum listed for the file `name` in `text` ("<64 hex digits>  <name>" lines, sha256sum's); empty: none. */
std::string FindSum(const std::string& text, const std::string& name);
/** A file's SHA-256 in small hex digits; empty when it can't be read. */
std::string GetFileSum(const std::string& path);

// --- where the game is installed ---

struct Install {
    std::string program;  // the running program. Kept from before the move: Linux later gives the path it was moved to
    std::string root;     // what an update replaces: the program's folder, on macOS the app. Empty: nothing to replace
    std::string stage;    // where the new version is put together: ROOT/update, on macOS beside the app
    bool isApp = false;   // root is a macOS app
    std::string version;  // the running program's, to be set by the game: an update cut off is left alone by a newer one
    /** The player's folders (saves, settings, mods), to be set by the game: whatever is or holds one is never moved. */
    std::vector<std::string> keeps;
};

/** The running program's. `name`: the game's, for the folder beside a macOS app. */
Install GetInstall(const std::string& name);

/** Who updates this install. */
enum Way {
    WAY_INSTALL,    // Download, then ApplyStaged
    WAY_FLATPAK,    // the player, with the new bundle
    WAY_APPIMAGE,   // AppImageUpdate, or the player: no AppImage is downloaded from here
    WAY_ANDROID,    // DownloadPackage, then Android's own installer, which asks
    WAY_ALTSTORE,   // iOS: AltStore or SideStore, from the game's source
    WAY_LAUNCHER,   // RecompLauncher, which started the game: nothing is to be checked, downloaded or put in place here
    WAY_ELSEWHERE,  // nobody: not a release's install (a build folder, a browser), or its folder can't be written
};

/** `file`: the program's name without ".exe"; an install without it isn't a release's. `why`, if given, says why for
 *  WAY_LAUNCHER and WAY_ELSEWHERE. Writes a file to see whether it can: ask once, not at every frame. */
Way GetWay(const Install& install, const std::string& file, std::string* why = nullptr);
/** Whether RecompLauncher started the game ($RECOMPLAUNCHER is 1). It installs and updates the game itself, and an
 *  update from here would replace files under it. */
bool IsLauncherStarted();

// --- the download ---

enum Outcome {
    OUTCOME_READY,
    OUTCOME_STOPPED,     // Progress::cancel
    OUTCOME_NO_FOLDER,   // can't write where the download goes
    OUTCOME_BROKE_OFF,   // why: what happened
    OUTCOME_NO_SUM,      // the release lists no checksum for the file
    OUTCOME_WRONG_SUM,   // the file isn't the one the release lists
    OUTCOME_NOT_PLACED,  // why: it couldn't be unpacked
};

struct Result {
    Outcome outcome = OUTCOME_BROKE_OFF;
    std::string why;
    std::string sum;   // the SHA-256 of what was downloaded, if it came whole
    std::string file;  // DownloadPackage's file
};

/** A download under way, for another thread to look at and to stop. A new one for each. */
struct Job {
    http::Progress progress;
    std::atomic<bool> isChecking{false};  // the bytes are here; they are checked and unpacked
};

/** Gets `release` and puts it together beside the install, ready for ApplyStaged. First the smaller way, when the release
 *  has it: its manifest and the files changed since this version, the others copied from the install. Whatever doesn't
 *  fit there (a file changed on this computer), the whole package. */
Result Download(const Program& program, const Release& release, const Install& install, Job* job);

/** Gets the release's package into `folder`, checked, and leaves it there (Android's APK). Files of an earlier download
 *  in the folder are removed: it is this function's alone. */
Result DownloadPackage(const Program& program, const Release& release, const std::string& folder, Job* job);

// --- putting it in place ---

/** A downloaded package unpacked into STAGE/new, its one top folder dropped, and marked as ready. */
bool Stage(const std::string& zip, const std::string& version, const Install& install, std::string* why);

struct DeltaCounts {
    int fromDelta = 0;  // files taken from the delta
    int kept = 0;       // files copied from the install as they are
};

/** The same from the install's unchanged files and the delta's, every file checked against the manifest (its text,
 *  already checked against the release's sums). Anything that doesn't match is false: take the whole package. */
bool StageDelta(const std::string& manifest, const std::string& deltaZip, const std::string& version,
                const Install& install, DeltaCounts* counts, std::string* why);

/** The version that waits for the next start; empty: none. */
std::string GetStaged(const Install& install);

enum Applied {
    APPLIED_NONE,    // nothing waited
    APPLIED_DONE,    // another version is in place: start `install.program` again, with the same arguments, and end
    APPLIED_FAILED,  // put back as it was, or nothing could be moved: go on. One put back isn't tried again
};

/** Moves a version that waits into place: the very first thing at the start, before other files of the install are
 *  open. Also removes what the update before replaced. Moves that were cut off (the power went) are finished first, or
 *  taken back. `version` gets the new one's; empty with APPLIED_DONE: the one before is back. */
Applied ApplyStaged(const Install& install, std::string* version);

}  // namespace update
}  // namespace pcc
