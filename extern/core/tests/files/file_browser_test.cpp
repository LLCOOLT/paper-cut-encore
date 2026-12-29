#include "pcc/file_browser.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "check.h"

using namespace pcc::files;
namespace fs = std::filesystem;

namespace {

void Touch(const fs::path& path) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "x";
}

}  // namespace

int main() {
    // Pattern matching.
    CHECK(matches("game.iso", "iso;rvz"));
    CHECK(matches("game.RVZ", "iso;rvz"));
    CHECK(!matches("game.bin", "iso;rvz"));
    CHECK(!matches("iso", "iso"));
    CHECK(matches("anything", ""));
    CHECK(matches("anything", "*"));
    CHECK(matches("anything.xyz", "iso;*"));

    // Path helpers.
    CHECK(parentOf("/a/b/c") == "/a/b");
    CHECK(parentOf("/a/") == "/");
    CHECK(parentOf("/") == "");
    CHECK(parentOf("C:/Games/TTYD") == "C:/Games");
    CHECK(parentOf("C:/Games") == "C:/");
    CHECK(parentOf("C:/") == "");
    CHECK(parentOf("bare") == "");
#ifdef _WIN32
    CHECK(parentOf("//server/share") == "");
    CHECK(parentOf("//server/share/sub") == "//server/share");
#endif
    CHECK(lastName("/a/b/c/") == "c");
    CHECK(lastName("/") == "/");
    CHECK(joined("C:/", "Games") == "C:/Games");
    CHECK(joined("C:/Games", "a.iso") == "C:/Games/a.iso");
    CHECK(joined("", "a.iso") == "a.iso");

    // Name validation & display sanitization.
    CHECK(goodName("save.gci"));
    CHECK(!goodName(""));
    CHECK(!goodName("."));
    CHECK(!goodName(".."));
    CHECK(!goodName("a/b"));
    CHECK(!goodName("a\\b"));
    CHECK(!goodName(std::string("a\x01", 2)));
#ifdef _WIN32
    CHECK(!goodName("a:b"));
    CHECK(!goodName("a*b"));
#endif
    CHECK(shown("abc") == "abc");
    CHECK(shown("Jos\xC3\xA9") == "Jos\xC3\xA9");
    CHECK(shown(std::string("a\x07\xFF" "b", 4)) == "a??b");

    // Linux mounts parsing.
    const std::string mounts =
        "/dev/sda1 /media/My\\040Drive ext4 rw 0 0\n"
        "/dev/sdb1 /media/My\\040Drive ext4 rw 0 0\n"  // duplicate
        "tmpfs /run/media/tmp tmpfs rw 0 0\n"         // ignored fs type
        "/dev/mmcblk0p2 /roms vfat rw 0 0\n"
        "/dev/sdc1 /home/user ext4 rw 0 0\n"          // ignored path
        "badline\n";
    const auto drives = drivesFrom(mounts);
    CHECK(drives.size() == 2);
    CHECK(drives[0] == "/media/My Drive");
    CHECK(drives[1] == "/roms");

    // Directory listing with sorting, hidden files, candidate fallback, file focus, maxEntries, and stop.
    const fs::path root = "fb_test_tmp";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "Beta", ec);
    fs::create_directories(root / "alpha", ec);
    fs::create_directories(root / ".hidden_dir", ec);
    fs::create_directories(root / "roms" / "gamecube", ec);
    Touch(root / "z.ISO");
    Touch(root / "a.txt");
    Touch(root / ".dot.iso");

    const std::string rootStr = root.generic_u8string();
    const Listing listed = list({"fb_does_not_exist_xyz", rootStr}, "iso;rvz");
    CHECK(listed.ok);
    CHECK(listed.dir == rootStr);
    CHECK(listed.focus.empty());
    CHECK(!listed.cut);
    CHECK(listed.entries.size() == 7);
    // Folders come first, sorted case-insensitively.
    CHECK(listed.entries[0].folder && listed.entries[0].name == ".hidden_dir" && !listed.entries[0].match);
    CHECK(listed.entries[1].folder && listed.entries[1].name == "alpha" && listed.entries[1].match);
    CHECK(listed.entries[2].folder && listed.entries[2].name == "Beta" && listed.entries[2].match);
    CHECK(listed.entries[3].folder && listed.entries[3].name == "roms" && listed.entries[3].match);
    // Files follow, sorted case-insensitively.
    CHECK(!listed.entries[4].folder && listed.entries[4].name == ".dot.iso" && !listed.entries[4].match);
    CHECK(!listed.entries[5].folder && listed.entries[5].name == "a.txt" && !listed.entries[5].match);
    CHECK(!listed.entries[6].folder && listed.entries[6].name == "z.ISO" && listed.entries[6].match);

    // File candidate opens its parent folder and focuses that file.
    const Listing focused = list({joined(rootStr, "z.ISO")}, "iso");
    CHECK(focused.ok && focused.dir == rootStr && focused.focus == "z.ISO");

    // maxEntries truncation and stop flag.
    const Listing capped = list({rootStr}, "*", nullptr, 2);
    CHECK(capped.ok && capped.cut && capped.entries.size() == 2);
    std::atomic<bool> stop{true};
    const Listing stopped = list({rootStr}, "*", &stop);
    CHECK(stopped.ok && stopped.cut && stopped.entries.empty());

    // places() emits Home, Own, extra roots, and detected game folders.
    std::vector<Place> found;
    places(rootStr, rootStr + "/own", {rootStr}, [&](const Place& p) { found.push_back(p); });
    CHECK(!found.empty() && found[0].kind == PlaceKind::Home && found[0].path == rootStr);
    bool sawOwn = false, sawGamecube = false, sawRoms = false;
    for (const Place& p : found) {
        sawOwn = sawOwn || (p.kind == PlaceKind::Own && p.path == rootStr + "/own");
        sawGamecube = sawGamecube || (p.kind == PlaceKind::Games && p.path == rootStr + "/roms/gamecube");
        sawRoms = sawRoms || (p.kind == PlaceKind::Games && p.path == rootStr + "/roms");
    }
    CHECK(sawOwn && sawGamecube && sawRoms);

    fs::remove_all(root, ec);
    return Finish();
}
