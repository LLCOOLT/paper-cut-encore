// Packages unpacked, put in place and put back, in folders of the test's own.
#include <stdlib.h>

#include <fstream>
#include <functional>

#include "check.h"
#include "package.h"
#include "packed.h"

using namespace pcc;
using namespace pcc::update;

namespace {

const bool IS_WINDOWS = GetPlatform().compare(0, 7, "windows") == 0;
const unsigned LINK = 0120777;

template <size_t N>
std::string ToText(const uint8_t (&bytes)[N]) {
    return std::string(bytes, bytes + N);
}

std::string MakeLines() {
    std::string text;
    for (int i = 0; i < 40; i++) {
        text += "Line " + std::to_string(i) + " of a made-up text, " + std::to_string(i * i % 97) + ".\n";
    }
    return text;
}

Install MakeInstall() {
    Install install;
    install.root = "install";
    install.stage = "install/update";
    return install;
}

std::string ReadText(const std::string& path) {
    std::vector<uint8_t> bytes;
    return ReadFile(path, &bytes) ? std::string(bytes.begin(), bytes.end()) : "(none)";
}

/** The folder without the lock's empty file, which stays except on Windows. */
Files ReadInstall(const std::string& folder) {
    Files files = ReadFolder(folder);
    files.erase("update/lock");
    files.erase(".game-update/lock");
    return files;
}

bool StageZip(const std::string& zip, const Install& install, std::string* why) {
    WriteFile("test.zip", zip);
    return Stage("test.zip", "2.0.0", install, why);
}

void TestUnpacking() {
    const Install install = MakeInstall();
    std::string why;
    MakeFiles("install", {{"game", "old"}});
    const std::vector<Item> items = {
        {"game-2.0.0/", ""},
        {"game-2.0.0/lines.txt", MakeLines(), 0100644, ToText(PACKED_LINES)},
        {"game-2.0.0/data/fixed.txt", "fixed codes, fixed codes, fixed codes", 0100755, ToText(PACKED_FIXED)},
        {"game-2.0.0/data\\stored.txt", "stored as it is", 0100644, ToText(PACKED_STORED)},
        {"game-2.0.0/Jos\xC3\xA9.txt", "plain"},
        {"game-2.0.0/empty.txt", ""},
        {"game-2.0.0/empty2.txt", "", 0100644, std::string("\x03\x00", 2)},
    };
    CHECK(StageZip(MakeZip(items), install, &why));
    CHECK(GetStaged(install) == "2.0.0");
    const Files expected = {{"lines.txt", MakeLines()},
                            {"data/fixed.txt", "fixed codes, fixed codes, fixed codes"},
                            {"data/stored.txt", "stored as it is"},
                            {"Jos\xC3\xA9.txt", "plain"},
                            {"empty.txt", ""},
                            {"empty2.txt", ""}};
    CHECK(ReadFolder("install/update/new") == expected);
    CHECK(ReadText("install/game") == "old");  // nothing changes before the next start

    // no top folder in common: none is dropped
    CHECK(StageZip(MakeZip({{"a/x", "1"}, {"b/y", "2"}}), install, &why));
    CHECK((ReadFolder("install/update/new") == Files{{"a/x", "1"}, {"b/y", "2"}}));
}

void TestDamaged() {
    const Install install = MakeInstall();
    std::string why;
    const std::vector<Item> items = {{"g/lines.txt", MakeLines(), 0100644, ToText(PACKED_LINES)}, {"g/b", "bbbb"}};
    const std::string good = MakeZip(items);
    CHECK(StageZip(good, install, &why));
    // cut off anywhere, there is no end record; a byte changed gives an error or the right files, never others
    for (size_t size = 0; size < good.size(); size += 23) {
        CHECK(!StageZip(good.substr(0, size), install, &why) && !why.empty());
        CHECK(GetStaged(install).empty() && GetFileKind("install/update/new") == KIND_NONE);
    }
    int refused = 0;
    for (size_t at = 0; at < good.size(); at += 5) {
        std::string bad = good;
        bad[at] = char(bad[at] ^ 0x55);
        if (!StageZip(bad, install, &why)) {
            refused++;
            continue;
        }
        for (const auto& file : ReadFolder("install/update/new")) {
            CHECK(file.second == MakeLines() || file.second == "bbbb" || file.second.empty());
        }
    }
    CHECK(refused > int(sizeof(PACKED_LINES)) / 5);
    CHECK(!StageZip(MakeZip({{"g/a", "text", 0100644, "", true}}), install, &why) &&
          why == "the zip is damaged (a file's checksum)");
    CHECK(!StageZip(MakeZip({}), install, &why) && why == "the zip is empty");
    CHECK(!StageZip("no zip at all, but a page that says the file isn't there", install, &why) && why == "the download isn't a zip");
    CHECK(!Stage("nowhere.zip", "2.0.0", install, &why) && why == "the download can't be read");
    CHECK(!Stage("test.zip", "2.0.0", Install(), &why) && why == "this isn't a release's install");
}

void TestOutside() {
    const Install install = MakeInstall();
    std::string why;
    for (const char* name : {"g/../../out", "g//out", "g/C:/out", "g/a/../../../out"}) {
        CHECK(!StageZip(MakeZip({{"g/a", "1"}, {name, "2"}}), install, &why));
        CHECK(why == "the zip has a file outside its folder");
        CHECK(GetStaged(install).empty() && GetFileKind("install/update/new") == KIND_NONE);
    }
    CHECK(GetFileKind("out") == KIND_NONE && GetFileKind("install/out") == KIND_NONE);
    if (!IS_WINDOWS) {
        CHECK(StageZip(MakeZip({{"g/lib/A", "1"}, {"g/lib/B", "A", LINK}}), install, &why));
        CHECK(std::filesystem::is_symlink("install/update/new/lib/B") && ReadText("install/update/new/lib/B") == "1");
        for (const char* target : {"/etc", "../../out", ""}) {
            CHECK(!StageZip(MakeZip({{"g/lib/A", "1"}, {"g/lib/B", target, LINK}}), install, &why));
        }
    }
}

void TestApply() {
    Install install = MakeInstall();
    std::string why, version;
    const Files before = {{"game", "old"}, {"data/a", "old a"}, {"data/gone", "x"}, {"other", "kept"}, {"saves/1", "mine"}};
    MakeFiles("install", before);
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE && version.empty());
    CHECK(ReadFolder("install") == before);

    install.keeps = {"install/saves/profile/"};
    const std::string zip =
        MakeZip({{"g/game", "new"}, {"g/data/a", "new a"}, {"g/added", "+"}, {"g/saves/1", "theirs"}, {"g/update/x", "?"}});
    CHECK(StageZip(zip, install, &why));
    CHECK(ApplyStaged(install, &version) == APPLIED_DONE && version == "2.0.0");
    Files after = ReadFolder("install");
    CHECK(after["update/old/game"] == "old" && after["update/old/data/gone"] == "x");  // until the next start
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
    const Files expected = {{"game", "new"}, {"data/a", "new a"}, {"added", "+"}, {"other", "kept"}, {"saves/1", "mine"}};
    CHECK(ReadInstall("install") == expected);

    CHECK(ApplyStaged(Install(), &version) == APPLIED_NONE);
}

/** An entry that can't be moved: the ones before it go back. */
void TestGoingBack() {
    const Install install = MakeInstall();
    std::string why, version;
    const Files before = {{"a", "old a"}, {"c/file", "old c"}, {"d", "old d"}};
    MakeFiles("install", before);
    CHECK(StageZip(MakeZip({{"g/a", "new a"}, {"g/b", "new b"}, {"g/c/file", "new c"}, {"g/d", "new d"}}), install, &why));
    // (c can't go to old/: a folder that isn't empty has its place there. ApplyStaged empties old/ first, so its place is
    // taken by a file held open on Windows, by a folder without rights elsewhere)
    std::ifstream held;
    if (IS_WINDOWS) {
        held.open("install/c/file");
    } else {
        std::filesystem::permissions("install/c", std::filesystem::perms(0));
    }
    const Applied applied = ApplyStaged(install, &version);
    held.close();
    if (!IS_WINDOWS) {
        std::filesystem::permissions("install/c", std::filesystem::perms(0755));
    }
    if (applied == APPLIED_DONE) {
        CHECK(!IS_WINDOWS);  // (elsewhere the move may be allowed; there is nothing to see then)
        return;
    }
    CHECK(applied == APPLIED_FAILED && version == "2.0.0");
    Files after = ReadFolder("install");
    for (const auto& file : before) {
        CHECK(after[file.first] == file.second);
    }
    CHECK(after.count("b") == 0);
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE);  // not tried again
}

/** The power goes after any of the moves: the next start finishes them, or takes them back, and nothing is left over. */
void TestCutOff() {
    Install install = MakeInstall();
    install.version = "1.0.0";
    const std::string list = "papercut-update 1\n2.0.0\n1.0.0\nold\n0 0 added\n1 0 data\n1 0 game\nend\n";
    const auto move = [](const std::string& from, const std::string& to) {
        std::filesystem::rename("install/" + from, "install/" + to);
    };
    const std::vector<std::function<void()>> moves = {
        [&] { move("update/new/added", "added"); },
        [&] { move("data", "update/old/data"); },
        [&] { move("update/new/data", "data"); },
        [&] { std::filesystem::create_hard_link("install/game", "install/update/old/game"); },
        [&] { move("update/new/game", "game"); },
    };
    const Files before = {{"data/a", "old a"}, {"game", "old"}};
    const Files after = {{"added", "+"}, {"data/a", "new a"}, {"game", "new"}};
    const auto cut = [&](size_t count) {
        std::string why;
        std::filesystem::remove_all("install");
        MakeFiles("install", before);
        CHECK(StageZip(MakeZip({{"g/added", "+"}, {"g/data/a", "new a"}, {"g/game", "new"}}), install, &why));
        std::filesystem::create_directories("install/update/old");
        WriteFile("install/update/moving", list);
        for (size_t i = 0; i < count; i++) {
            moves[i]();
        }
        CHECK(!StageZip("another", install, &why) && why == "the last update isn't finished");
    };
    std::string version;
    for (size_t count = 0; count <= moves.size(); count++) {
        cut(count);
        // (all in place: the program that runs is the new one already)
        const bool isAll = count == moves.size();
        CHECK(ApplyStaged(install, &version) == (isAll ? APPLIED_NONE : APPLIED_DONE) && (isAll || version == "2.0.0"));
        CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
        CHECK(ReadInstall("install") == after);

        // the new game's file is gone: all of it goes back
        if (count < moves.size()) {
            cut(count);
            RemoveFile("install/update/new/game");
            RemoveFile("install/update/old/game");
            CHECK(ApplyStaged(install, &version) == APPLIED_DONE && version.empty());
            CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
            CHECK(ReadInstall("install") == before);
        }
    }
    // a newer version unpacked by hand over it stays
    cut(3);
    MakeFiles("install", {{"added", "3"}, {"data/a", "3"}, {"game", "3"}});
    install.version = "3.0.0";
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
    CHECK((ReadInstall("install") == Files{{"added", "3"}, {"data/a", "3"}, {"game", "3"}}));
    // half a list was never begun
    install.version = "1.0.0";
    cut(0);
    WriteFile("install/update/moving", list.substr(0, 40));
    RemoveFile("install/update/ready");
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE && ReadInstall("install") == before);
}

/** Windows: the new file can't go back to new/ (no rights to add files there): the old one takes its place again all the
 *  same. */
void TestGoingBackOver() {
    const Install install = MakeInstall();
    std::string why, version;
    MakeFiles("install", {{"a", "old a"}, {"c/file", "old c"}});
    CHECK(StageZip(MakeZip({{"g/a", "new a"}, {"g/c/file", "new c"}}), install, &why));
    CHECK(system("icacls install\\update\\new /deny *S-1-1-0:(WD) >nul") == 0);  // (S-1-1-0: everyone)
    std::ifstream held("install/c/file");
    CHECK(ApplyStaged(install, &version) == APPLIED_FAILED);
    held.close();
    CHECK(system("icacls install\\update\\new /remove:d *S-1-1-0 >nul") == 0);
    CHECK(ReadText("install/a") == "old a" && ReadText("install/c/file") == "old c");
}

/** A player's link in a folder that an update replaces: the link goes with the old folder, what it leads to stays. */
void TestPlayersLink() {
    const Install install = MakeInstall();
    std::string why, version;
    MakeFiles("mine", {{"save", "mine"}});
    MakeFiles("install", {{"game", "old"}, {"data/a", "old a"}});
    if (IS_WINDOWS) {  // (a junction, which needs no rights: the usual way to keep mods or saves on another disk)
        CHECK(system("mklink /J install\\data\\mods mine >nul") == 0);
    } else {
        std::filesystem::create_directory_symlink(std::filesystem::absolute("mine"), "install/data/mods");
    }
    CHECK(ReadText("install/data/mods/save") == "mine");
    CHECK(StageZip(MakeZip({{"g/game", "new"}, {"g/data/a", "new a"}}), install, &why));
    CHECK(ApplyStaged(install, &version) == APPLIED_DONE);
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
    CHECK(ReadText("mine/save") == "mine");
    CHECK(GetFileKind("install/update/old") == KIND_NONE);
}

/** Windows: a file whose name is no valid UTF-16, so that it has none in UTF-8, in a folder that an update replaced. */
void TestStrangeName() {
    const Install install = MakeInstall();
    std::string why, version;
    MakeFiles("install", {{"game", "old"}, {"data/a", "old a"}});
    std::ofstream(std::filesystem::path(L"install/data/bad\xD800name")) << "x";
    CHECK(StageZip(MakeZip({{"g/game", "new"}, {"g/data/a", "new a"}}), install, &why));
    CHECK(ApplyStaged(install, &version) == APPLIED_DONE);
    bool isThrown = false;
    try {
        CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
    } catch (const std::exception&) {
        isThrown = true;  // (the game would end here at every start)
    }
    CHECK(!isThrown && GetFileKind("install/update/old") == KIND_NONE);
}

void TestDelta() {
    const Install install = MakeInstall();
    DeltaCounts counts;
    std::string why, version;
    const Files before = {{"game", "old"}, {"data/same", "same"}, {"gone", "x"}};
    const std::vector<Item> files = {{"game", "new"}, {"data/same", "same"}, {"added", "+"}, {"empty", ""}};
    const std::string manifest = MakeManifest("2.0.0", files);
    const std::vector<Item> changed = {{"g/game", "new"}, {"g/added", "+"}, {"g/empty", ""}};
    const auto stage = [&](const std::string& list, const std::vector<Item>& delta) {
        WriteFile("delta.zip", MakeZip(delta));
        const bool ok = StageDelta(list, "delta.zip", "2.0.0", install, &counts, &why);
        CHECK(ok == (GetStaged(install) == "2.0.0"));
        CHECK(ok || GetFileKind("install/update/new") == KIND_NONE);
        return ok;
    };
    MakeFiles("install", before);
    CHECK(stage(manifest, changed) && counts.fromDelta == 3 && counts.kept == 1);
    CHECK((ReadFolder("install/update/new") == Files{{"game", "new"}, {"data/same", "same"}, {"added", "+"}, {"empty", ""}}));

    CHECK(!stage(manifest, {{"g/game", "newer"}, {"g/added", "+"}, {"g/empty", ""}}) &&
          why == "a file doesn't match the release's list: game");
    CHECK(!stage(manifest, {{"g/game", "new"}, {"g/empty", ""}}) && why == "a file the update keeps isn't here: added");
    CHECK(!stage(MakeManifest("2.0.1", files), changed) && why == "the release's file list is of another kind");
    CHECK(!stage("{}", changed) && !stage("not a list", changed));
    CHECK(!stage(MakeManifest("2.0.0", {{"../game", "new"}}), changed) &&
          why == "the release's file list names a file outside its folder");
    CHECK(!stage(MakeManifest("2.0.0", {{"a/b", "../../../x", LINK}}), changed) &&
          why == "the release's file list names a file outside its folder");
    WriteFile("install/data/same", "changed on this computer");
    CHECK(!stage(manifest, changed) && why == "a file doesn't match the release's list: data/same");
}

/** A macOS app: replaced as a whole, under the name the player gave it. */
void TestApp() {
    Install install;
    install.isApp = true;
    install.root = "apps/My Name.app";
    install.stage = "apps/.game-update";
    DeltaCounts counts;
    std::string why, version;
    MakeFiles("apps", {{"My Name.app/Contents/MacOS/game", "old"}, {"My Name.app/Contents/lib", "lib"}});
    const std::string manifest = MakeManifest(
        "2.0.0", {{"Game.app/Contents/MacOS/game", "new"}, {"Game.app/Contents/lib", "lib"}, {"HOW TO PLAY.txt", "play"}});
    WriteFile("delta.zip", MakeZip({{"g/Game.app/Contents/MacOS/game", "new"}, {"g/HOW TO PLAY.txt", "play"}}));
    CHECK(StageDelta(manifest, "delta.zip", "2.0.0", install, &counts, &why) && counts.fromDelta == 1 && counts.kept == 1);
    CHECK(ApplyStaged(install, &version) == APPLIED_DONE);
    CHECK(ApplyStaged(install, &version) == APPLIED_NONE);
    CHECK((ReadInstall("apps") == Files{{"My Name.app/Contents/MacOS/game", "new"}, {"My Name.app/Contents/lib", "lib"}}));

    // the whole package has notes beside the app: they aren't installed
    CHECK(StageZip(MakeZip({{"g/Game.app/Contents/MacOS/game", "3"}, {"g/HOW TO PLAY.txt", "play"}}), install, &why));
    CHECK(ApplyStaged(install, &version) == APPLIED_DONE && ApplyStaged(install, &version) == APPLIED_NONE);
    CHECK((ReadInstall("apps") == Files{{"My Name.app/Contents/MacOS/game", "3"}}));
}

void TestWay() {
    const Install own = GetInstall("game");
    CHECK(!own.program.empty() && GetFileKind(own.program) == KIND_FILE);
    std::string why;
    Install install = MakeInstall();
    MakeFiles("install", {{IS_WINDOWS ? "game.exe" : "game", "x"}});
    if (GetWay(install, "game", &why) == WAY_LAUNCHER) {
        return;  // (the test itself was started by it)
    }
    CHECK(GetWay(install, "game", &why) == WAY_INSTALL && why.empty());
    CHECK(ReadFolder("install").size() == 1);  // the file it tried with is gone
    CHECK(GetWay(install, "othergame", &why) == WAY_ELSEWHERE && why == "this isn't a release's install");
    install.stage = IS_WINDOWS ? "install/game.exe" : "install/game";  // no folder can be made there
    CHECK(GetWay(install, "game", &why) == WAY_ELSEWHERE && why == "the install's folder can't be written");
    CHECK(GetWay(Install(), "game") == WAY_ELSEWHERE);
}

}  // namespace

int main() {
    TestUnpacking();
    TestDamaged();
    TestOutside();
    TestApply();
    TestGoingBack();
    TestCutOff();
    TestPlayersLink();
    if (IS_WINDOWS) {
        TestGoingBackOver();
        TestStrangeName();
    }
    TestDelta();
    TestApp();
    TestWay();
    return Finish();
}
