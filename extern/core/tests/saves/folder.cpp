#include <filesystem>

#include "../../src/saves/hash.h"
#include "../../src/saves/system.h"
#include "../../src/saves/zip.h"
#include "helper.h"
#include "pcc/saves_folder.h"

namespace {

// --- where the data is ---

void TestPlaces() {
    CHECK(RemoveTree("places"));
    CHECK(GetProgramFolder("C:\\Games\\Paper\\") == "C:\\Games\\Paper\\" && GetProgramFolder("/opt/paper/game") == "/opt/paper/");
    CHECK(GetProgramFolder("/tmp/mount/usr/bin/", "/home/me/Paper.AppImage") == "/home/me/" && GetProgramFolder("").empty());
    Places places;
    places.program = "places/program/";
    places.system = "places/system";
    places.systemCache = "places/system/cache";
    CHECK(MakeFolders("places/program"));
    DataFolder found = FindDataFolder(places);
    CHECK(found.source == SOURCE_SYSTEM && found.data == places.system && found.isReady && !found.isPortable);
    CHECK(Look(found.data) == THERE_FOLDER && Look(found.cache) == THERE_FOLDER);
    Put("places/program/portable.txt", "");
    found = FindDataFolder(places);
    CHECK(found.source == SOURCE_PORTABLE && found.isPortable && found.data == "places/program/User" && found.cache == "places/program/Cache");
    places.chosen = "places/chosen";
    found = FindDataFolder(places);
    CHECK(found.source == SOURCE_CHOSEN && found.isPortable && found.data == "places/chosen" && found.cache == "places/program/Cache");
    places.chosen.clear();
    places.launcher = "places/launcher";
    found = FindDataFolder(places);
    CHECK(found.source == SOURCE_LAUNCHER && !found.isPortable && found.data == "places/launcher/User" &&
          found.cache == "places/launcher/cache");
    // it can't be made: said, and no other folder is used in silence
    places.launcher = "places/file";
    Put("places/file", "");
    found = FindDataFolder(places);
    CHECK(!found.isReady && found.source == SOURCE_LAUNCHER);
    CHECK(!FindDataFolder(Places()).isReady);
}

void TestPortable() {
    const Tree data = {{"settings.txt", "a=1\n"}, {"cards/1.sav", std::string(300000, 's')}};
    std::string error;
    for (const Ending ending : ENDINGS) {
        for (int n = 0;; n++) {
            CHECK(RemoveTree("portable"));
            PutTree("portable/data", data);
            Put("portable/data/2.sav.tmp", "half");
            Put("portable/program/User/old.sav", "from the time before");
            bool ok, hasFailed;
            {
                FailingDisk disk(ending, n);
                ok = MakePortable("portable/data", "portable/program/", "a note\n", &error);
                hasFailed = disk.hasFailed;
            }
            // the old saves are somewhere, and portable.txt is there only with all of the new ones
            const Tree all = ReadTree("portable/program");
            int old = 0;
            for (const auto& file : all) {
                old += file.second == "from the time before";
            }
            CHECK(old == 1);
            CHECK((all.count("portable.txt") != 0) == ok && ReadTree("portable/data").size() == 3);
            if (ok) {
                CHECK(ReadTree("portable/program/User") == data);
            } else {
                CHECK(ending != ENDING_DISK || (all.size() == 1 && all.count("User/old.sav") != 0));
            }
            // and the next time it works
            CHECK(ok || (MakePortable("portable/data", "portable/program/", "", &error) && ReadTree("portable/program/User") == data));
            if (!hasFailed) {
                break;
            }
        }
    }
    CHECK(LeavePortable("portable/program", &error) && Look("portable/program/portable.txt") == THERE_NOTHING);
    CHECK(ReadTree("portable/program/User") == data);
    CHECK(!MakePortable("portable/none", "portable/program", "", &error) && !MakePortable("portable/data", "", "", &error));
    CHECK(MakePortable("portable/program/User", "portable/program", "", &error) && ReadTree("portable/program/User") == data);
}

// --- the keeper ---

const Tree MINE = {{"settings.txt", "language=0\n"}, {"list.txt", "mine\n"}, {"us/1.sav", "S-us-E"}, {"both/2.sav", "S-mine-E"}};
const Tree OTHERS = {{"settings.txt", "language=1\n"}, {"list.txt", "others\n"}, {"jp/1.sav", "S-jp-E"}, {"both/2.sav", "S-others-E"}};

Folders GetFolders(const std::string& root) {
    Folders folders;
    folders.data = root + "/data";
    folders.backups = root + "/backups";
    folders.work = root + "/work";
    folders.staging = root + "/data/.game-staging";  // (in the folder itself, as on a phone)
    folders.origin = root + "/support/origin.txt";
    return folders;
}

Rules GetRules() {
    Rules rules;
    rules.game = "A Game";
    rules.tag = "game";
    rules.keep = 2;
    rules.skips = [](const std::string& path) { return path == "cache"; };
    rules.staysBehind = [](const std::string& path) { return path == "log.txt"; };
    rules.check = [](const std::string& path, const std::string& file) {
        const std::string text = ReadAll(file);
        return EndsWith(path, ".sav") && (text.empty() || text.back() != 'E') ? path + " isn't a whole save" : std::string();
    };
    rules.isMerged = [](const std::string& path) { return path == "list.txt"; };
    rules.merge = [](const std::string&, const std::string& coming, const std::string& here) {
        const std::string joined = (IsFile(here) ? ReadAll(here) : std::string()) + ReadAll(coming);
        return WriteWhole(coming, joined, nullptr) ? MERGE_USE : MERGE_FAILED;
    };
    return rules;
}

int CountBackups(Keeper* keeper, const std::string& reason) {
    int count = 0;
    for (const FolderBackup& backup : keeper->ListBackups()) {
        count += backup.reason == reason;
    }
    return count;
}

std::string FindBackup(Keeper* keeper, const std::string& reason) {
    for (const FolderBackup& backup : keeper->ListBackups()) {
        if (backup.reason == reason) {
            return backup.file;
        }
    }
    return std::string();
}

/** What the data folder would be if the backup were put into an empty one. */
Tree ReadBackup(const std::string& root, const std::string& file, const std::string& folder = "backups") {
    std::vector<ZipEntry> entries;
    std::string error, text;
    Tree tree;
    const std::string zip = root + "/" + folder + "/" + file;
    CHECK(ListZip(zip, &entries, &error));
    for (const ZipEntry& entry : entries) {
        if (BeginsWith(entry.name, "Saves/")) {
            CHECK(ReadZipText(zip, entry.name, &text, &error));
            tree[entry.name.substr(6)] = text;
        }
    }
    return tree;
}

bool HasProblem(const std::vector<Notice>& notices) {
    for (const Notice& notice : notices) {
        if (notice.isProblem) {
            return true;
        }
    }
    return false;
}

/** The other app's move file. */
void MakeMoveFile(const std::string& root, const std::string& path) {
    std::string error;
    int files = 0;
    PutTree(root + "/data", OTHERS);
    Put(root + "/data/log.txt", "a log");
    Put(root + "/data/cache/x", "a picture");
    const Tree before = ReadTree(root + "/data");
    CHECK(Keeper(GetFolders(root), GetRules()).WriteMoveFile("jp", path, &files, &error) && files == 5);
    CHECK(ReadTree(root + "/data") == before);
}

void TestFirstBackup() {
    CHECK(RemoveTree("first"));
    Rules rules = GetRules();
    rules.firstBackup = "before-2.0.0";
    Keeper keeper(GetFolders("first"), rules);
    CHECK(!keeper.NeedsWork() && keeper.AtStart().empty() && keeper.ListBackups().empty());  // a new install
    CHECK(RemoveTree("first"));
    PutTree("first/data", MINE);
    // no room: said, nothing changed, tried again
    Put("first/backups", "a file where the folder should be");
    CHECK(keeper.NeedsWork() && HasProblem(keeper.AtStart()) && ReadTree("first/data") == MINE && keeper.NeedsWork());
    CHECK(Remove("first/backups") && keeper.AtStart().empty() && CountBackups(&keeper, "before-2.0.0") == 1);
    CHECK(!keeper.NeedsWork() && keeper.AtStart().empty() && keeper.ListBackups().size() == 1);
    CHECK(ReadBackup("first", keeper.ListBackups()[0].file) == MINE && keeper.ListBackups()[0].date.size() == 16);
    // one cut off part way goes
    Put("first/backups/game-backup-20260102-030405-x.zip.part", "half a zip");
    CHECK(keeper.AtStart().empty() && ReadTree("first/backups").size() == 1);
    std::string error;
    CHECK(!keeper.BackUp("../x", nullptr, &error) && !keeper.BackUp("x-2", nullptr, &error) && !keeper.BackUp("", nullptr, &error));
}

void TestRestore() {
    CHECK(RemoveTree("restore"));
    PutTree("restore/data", MINE);
    Put("restore/data/cache/x", "a picture");
    Keeper keeper(GetFolders("restore"), GetRules());
    std::string first, error;
    CHECK(keeper.BackUp("mine", &first, &error) && ReadBackup("restore", first) == MINE);
    Tree later = MINE;
    later["us/1.sav"] = "S-later-E";
    later["new.sav"] = "S-new-E";
    PutTree("restore/data", later);
    CHECK(keeper.RequestRestore(first, &error) && keeper.NeedsWork());
    std::vector<Step> steps;
    const std::vector<Notice> notices = keeper.AtStart([&](Step step, int) { steps.push_back(step); });
    CHECK(notices.size() == 1 && !notices[0].isProblem && !keeper.NeedsWork());
    CHECK(steps.front() == STEP_LOOK && steps.back() == STEP_RESTORE);
    Tree expected = MINE;
    expected["new.sav"] = "S-new-E";  // a file made since stays
    expected["cache/x"] = "a picture";
    CHECK(ReadTree("restore/data") == expected);
    const std::string undo = FindBackup(&keeper, "before-restore");
    CHECK(ReadBackup("restore", undo) == later);
    CHECK(keeper.RequestRestore(undo, &error) && !HasProblem(keeper.AtStart()) && ReadAll("restore/data/us/1.sav") == "S-later-E");

    // the restores' own backups are limited, the player's stay, and the one restored too
    for (int i = 0; i < 4; i++) {
        CHECK(keeper.RequestRestore(undo, &error) && !HasProblem(keeper.AtStart()));
    }
    CHECK(CountBackups(&keeper, "before-restore") == 3 && CountBackups(&keeper, "mine") == 1);
    CHECK(Look("restore/backups/" + undo) == THERE_FILE);

    // a damaged one: nothing changed, and it isn't tried at each start
    const Tree now = ReadTree("restore/data");
    const std::string zip = "restore/backups/" + first, whole = ReadAll(zip);
    std::string bad = whole;
    bad[bad.find("S-us-E") + 2] = 'x';
    for (const std::string& text : {bad, whole.substr(0, whole.size() / 2), std::string()}) {
        Put(zip, text);
        CHECK(keeper.RequestRestore(first, &error) && HasProblem(keeper.AtStart()) && ReadTree("restore/data") == now && !keeper.NeedsWork());
    }
    CHECK(!keeper.RequestRestore("none.zip", &error) && !keeper.RequestRestore("../work/journal.txt", &error));
    // no room for the backup that comes first
    Put(zip, whole);
    CHECK(keeper.RequestRestore(first, &error));
    {
        FailingDisk disk(ENDING_DISK, 0);
        CHECK(HasProblem(keeper.AtStart()));
    }
    CHECK(ReadTree("restore/data") == now);
}

void TestImport() {
    CHECK(RemoveTree("import") && RemoveTree("other"));
    MakeMoveFile("other", "move.zip");
    PutTree("import/data", MINE);
    Keeper keeper(GetFolders("import"), GetRules());
    Staged staged;
    std::string error;

    // cut short, or a byte of a save changed: refused, nothing waits, nothing changed
    const std::string whole = ReadAll("move.zip");
    std::string bad = whole;
    bad[bad.find("S-jp-E") + 2] = 'x';
    for (const std::string& text : {bad, whole.substr(0, whole.size() / 2), std::string("no zip")}) {
        Put("bad.zip", text);
        CHECK(!keeper.StageImport("bad.zip", &staged, &error) && !error.empty() && Look(GetFolders("import").staging) == THERE_NOTHING);
    }
    CHECK(ReadTree("import/data") == MINE && !keeper.NeedsWork());

    // the player keeps the files here: the others are kept in a backup
    CHECK(keeper.StageImport("move.zip", &staged, &error) && staged.from == "jp" && staged.files == 4);
    CHECK(staged.conflicts == std::vector<std::string>({"both/2.sav", "settings.txt"}) && staged.left.empty());
    CHECK(keeper.RequestImport(staged, false, &error) && ReadAll("import/data/both/2.sav") == "S-mine-E" && !keeper.WasImported("jp"));
    std::vector<Notice> notices = keeper.AtStart();
    CHECK(notices.size() == 1 && !notices[0].isProblem && keeper.WasImported("jp") && ReadAll("import/support/origin.txt") == "jp");
    Tree expected = MINE;
    expected["jp/1.sav"] = "S-jp-E";
    expected["list.txt"] = "mine\nothers\n";
    CHECK(ReadTree("import/data") == expected);
    CHECK(ReadBackup("import", FindBackup(&keeper, "before-move-from-jp")) == MINE);
    const Tree unused = {{"both/2.sav", "S-others-E"}, {"settings.txt", "language=1\n"}};
    CHECK(ReadBackup("import", FindBackup(&keeper, "moved-from-jp")) == unused);

    // the same again, with the other app's files
    CHECK(keeper.StageImport("move.zip", &staged, &error) && staged.conflicts.size() == 2 && keeper.RequestImport(staged, true, &error));
    CHECK(!HasProblem(keeper.AtStart()) && ReadAll("import/data/both/2.sav") == "S-others-E");

    // a start in between without an answer drops what waited; so does the player
    CHECK(keeper.StageImport("move.zip", &staged, &error) && keeper.NeedsWork() && keeper.AtStart().empty() && !keeper.NeedsWork());
    CHECK(keeper.StageImport("move.zip", &staged, &error));
    keeper.DropStaging();
    CHECK(!keeper.NeedsWork());
    // files that waited are gone: nothing is done by halves
    CHECK(keeper.StageImport("move.zip", &staged, &error) && keeper.RequestImport(staged, true, &error));
    CHECK(Remove(GetFolders("import").staging + "/jp/1.sav"));
    const Tree now = ReadTree("import/data");
    CHECK(HasProblem(keeper.AtStart()) && !keeper.NeedsWork());
    Tree after = ReadTree("import/data");
    CHECK(after.size() + 3 == now.size());  // (`now` had the three that waited in it)
}

std::string Sha(const std::string& text) {
    Sha256 hash;
    hash.Add(text.data(), text.size());
    return hash.GetHex();
}

void TestOddNames() {
    CHECK(RemoveTree("names"));
    std::vector<std::string> ordinary = {"music/my song..mp3", "music/...a.ogg", "caf\xC3\xA9 \xE3\x81\x82.sav"};
    std::vector<std::string> odd = {"../out.txt", "/abs.txt", "a/../../b.txt", "music/a\nb.mp3"};
#ifdef _WIN32
    odd.insert(odd.end(), {"music/aux.mp3", "music/Act 1: a song.mp3", "C:/x.txt", "..\\y.txt", "music/why?.mp3"});
#else
    ordinary.push_back("back\\slash.mp3");  // (a plain name there: no folder "back" is made)
#endif
    std::vector<ZipFile> files;
    std::string list = "game-move 1\nfrom jp\n", error;
    int i = 0;
    for (const auto* names : {&ordinary, &odd}) {
        for (const std::string& name : *names) {
            const std::string file = "names/in/" + std::to_string(i++), text = name + "E";
            Put(file, text);
            files.push_back({"Saves/" + name, file});
            list += Sha(text) + " 1 " + name + "\n";
        }
    }
    CHECK(WriteZip("names.zip", {{"game-move.txt", list}}, files, nullptr, &error));
    Keeper to(GetFolders("names/to"), GetRules()), back(GetFolders("names/back"), GetRules());
    Staged staged;
    CHECK(to.StageImport("names.zip", &staged, &error) && staged.files == int(ordinary.size()) && staged.left.size() == odd.size());
    CHECK(to.RequestImport(staged, true, &error));
    std::vector<Notice> notices = to.AtStart();
    CHECK(notices.size() == 1 && !notices[0].isProblem && notices[0].text.find("Left out, because of their names: ") != std::string::npos);
    const std::string zip = "game-backup-20260102-030405-names.zip";
    CHECK(MakeFolders("names/back/backups") && WriteZip("names/back/backups/" + zip, {}, files, nullptr, &error));
    CHECK(back.RequestRestore(zip, &error));
    notices = back.AtStart();
    CHECK(notices.size() == 1 && !notices[0].isProblem && notices[0].text.find("Left out, because of their names: ") != std::string::npos);
    for (const char* root : {"names/to/data", "names/back/data"}) {
        const Tree tree = ReadTree(root);
        CHECK(tree.size() == ordinary.size());
        for (const std::string& name : ordinary) {
            CHECK(tree.count(name) != 0 && tree.at(name) == name + "E");
        }
    }
    CHECK(Look("names/to/out.txt") == THERE_NOTHING && Look("names/out.txt") == THERE_NOTHING && Look("b.txt") == THERE_NOTHING);
    // a list that names a file outside, one the zip doesn't have, a file that the list doesn't, a strange app
    const std::string hash = Sha("x");
    Put("names/x", "x");
    for (const std::string& bad : {"game-move 1\nfrom jp\n" + hash + " 1 ../x\n", "game-move 1\nfrom jp\n" + hash + " 1 y\n" + hash + " 1 x\n",
                                   std::string("game-move 1\nfrom jp\n"), "game-move 1\nfrom ../jp\n" + hash + " 1 x\n",
                                   "game-move 2\nfrom jp\n" + hash + " 1 x\n"}) {
        CHECK(WriteZip("names.zip", {{"game-move.txt", bad}}, {{"Saves/x", "names/x"}}, nullptr, &error));
        CHECK(!to.StageImport("names.zip", &staged, &error) && !to.NeedsWork());
    }
}

/** Ends the program, or fills the disk, at each step of a restore and of a move. Whatever happens: after a start with a
 *  good disk the data is what it was or what was asked for, whole, and what was replaced is in a backup. */
void TestFailingDisk() {
    CHECK(RemoveTree("other"));
    MakeMoveFile("other", "move.zip");
    int steps = 0, finished = 0, dropped = 0;
    for (const bool isMove : {false, true}) {
        Tree wanted = isMove ? OTHERS : MINE;
        wanted["us/1.sav"] = MINE.at("us/1.sav");
        wanted["list.txt"] = isMove ? "mine\nothers\n" : "mine\n";
        for (const Ending ending : ENDINGS) {
            for (int n = 0;; n++, steps++) {
                CHECK(RemoveTree("fail"));
                PutTree("fail/data", MINE);
                Tree before = MINE;
                std::string error, first;
                {
                    Keeper keeper(GetFolders("fail"), GetRules());
                    if (isMove) {
                        Staged staged;
                        CHECK(keeper.StageImport("move.zip", &staged, &error) && keeper.RequestImport(staged, true, &error));
                    } else {
                        CHECK(keeper.BackUp("mine", &first, &error));
                        before["settings.txt"] = "language=7\n";
                        before["both/2.sav"] = "S-later-E";
                        PutTree("fail/data", before);
                        CHECK(keeper.RequestRestore(first, &error));
                    }
                }
                bool hasFailed;
                {
                    Keeper keeper(GetFolders("fail"), GetRules());
                    FailingDisk disk(ending, n);
                    keeper.AtStart();
                    hasFailed = disk.hasFailed;
                }
                Keeper keeper(GetFolders("fail"), GetRules());
                keeper.AtStart();
                const Tree now = ReadTree("fail/data");
                CHECK(now == before || now == wanted);
                CHECK(hasFailed || now == wanted);
                CHECK(!keeper.NeedsWork());
                (now == wanted ? finished : dropped)++;
                if (now == wanted) {
                    bool isKept = false;
                    for (const FolderBackup& backup : keeper.ListBackups()) {
                        isKept = isKept || ReadBackup("fail", backup.file) == before;
                    }
                    CHECK(isKept && (!isMove || (keeper.WasImported("jp") && ReadAll("fail/support/origin.txt") == "jp")));
                }
                if (!hasFailed) {
                    break;
                }
            }
        }
    }
    printf("%d ends part way: %d finished, %d as before\n", steps, finished, dropped);
    CHECK(finished > 8 && dropped > 8);
}

/** A file was in use as a restore was done, the player went on playing, and the next start finishes the restore. */
void TestPlayedOn() {
    CHECK(RemoveTree("on"));
    PutTree("on/data", MINE);
    Keeper keeper(GetFolders("on"), GetRules());
    std::string first, error;
    CHECK(keeper.BackUp("mine", &first, &error));
    Put("on/data/us/1.sav", "S-later-E");
    CHECK(keeper.RequestRestore(first, &error));
    const auto lock = [](Action action, const std::string& path) { return action != ACTION_RENAME || !EndsWith(path, "data/us/1.sav"); };
    SetFault(lock);
    CHECK(HasProblem(keeper.AtStart()) && keeper.NeedsWork());
    SetFault(nullptr);
    CHECK(ReadAll("on/data/us/1.sav") == "S-later-E");
    Put("on/data/us/1.sav", "S-hours-later-E");
    SetFault(lock);
    Staged staged;
    CHECK(HasProblem(keeper.AtStart()) && !keeper.StageImport("move.zip", &staged, &error) && ReadAll("on/data/us/1.sav") == "S-hours-later-E");
    SetFault(nullptr);
    const std::vector<Notice> notices = keeper.AtStart();
    CHECK(notices.size() == 1 && !notices[0].isProblem && ReadTree("on/data") == MINE && !keeper.NeedsWork());
    CHECK(ReadBackup("on", FindBackup(&keeper, "before-finish")).at("us/1.sav") == "S-hours-later-E");
#ifdef _WIN32
    // and one that is really in use
    Put("on/data/us/1.sav", "S-later-E");
    CHECK(keeper.RequestRestore(first, &error));
    FILE* file = fopen("on/data/us/1.sav", "rb");
    CHECK(file != nullptr && HasProblem(keeper.AtStart()));
    fclose(file);
    CHECK(keeper.AtStart().empty() && ReadTree("on/data") == MINE);
#endif
}

void TestJournals() {
    CHECK(RemoveTree("journal"));
    PutTree("journal/data", MINE);
    const Folders folders = GetFolders("journal");
    Keeper keeper(folders, GetRules());
    // one that was never whole: dropped with what waited
    Put(folders.staging + "/settings.txt", "language=9\n");
    Put("journal/work/journal.txt", "game-journal 2\nM - settings.txt\n");
    CHECK(keeper.NeedsWork() && keeper.AtStart().empty() && ReadTree("journal/data") == MINE && !keeper.NeedsWork());
    // the form from before, with whole paths, one rename made already
    Put(folders.staging + "/new.txt", "new\n");
    Put("journal/work/journal.txt", "game-journal 1\nM " + folders.staging + "/settings.txt\t" + folders.data + "/settings.txt\nM " +
                                        folders.staging + "/new.txt\t" + folders.data + "/new.txt\nK " + folders.origin + "\teu\ncommit\n");
    keeper.AtStart();
    Tree expected = MINE;
    expected["new.txt"] = "new\n";
    CHECK(ReadTree("journal/data") == expected && ReadAll(folders.origin) == "eu" && !keeper.NeedsWork());
    // the whole folder moved meanwhile, as a phone does with an app's
    Put(folders.staging + "/new.txt", "newer\n");
    Put("journal/work/journal.txt", "game-journal 2\nM - new.txt\nO us\ncommit\n");
    CHECK(RemoveTree("journal2") && Rename("journal", "journal2", nullptr));
    Keeper moved(GetFolders("journal2"), GetRules());
    moved.AtStart();
    expected["new.txt"] = "newer\n";
    CHECK(ReadTree("journal2/data") == expected && ReadAll("journal2/support/origin.txt") == "us" && !moved.NeedsWork());
}

/** A zip as another device made it, with these files, and a list for a move. */
void MakeZip(const std::string& zip, const std::vector<std::pair<std::string, std::string>>& contents) {
    std::vector<ZipFile> files;
    std::string list = "game-move 1\nfrom jp\n", error;
    for (const auto& file : contents) {
        const std::string from = "zipped/" + std::to_string(files.size());
        Put(from, file.second);
        files.push_back({"Saves/" + file.first, from});
        list += Sha(file.second) + " 1 " + file.first + "\n";
    }
    CHECK(MakeFolders(GetFolder(zip)) && WriteZip(zip, {{"game-move.txt", list}}, files, nullptr, &error));
}

const std::string BACKUP = "game-backup-20260102-030405-phone.zip";

/** Two names from a phone that are one file on Windows: one is brought in, the other named, and nothing fails. */
void TestSameNames() {
#ifdef _WIN32
    CHECK(RemoveTree("same"));
    Keeper keeper(GetFolders("same"), GetRules());
    std::string error;
    MakeZip("same/backups/" + BACKUP, {{"music/A.ogg", "one"}, {"music/a.ogg", "two"}, {"us/1.sav", "S-us-E"}});
    const Tree expected = {{"music/A.ogg", "one"}, {"us/1.sav", "S-us-E"}};
    CHECK(keeper.RequestRestore(BACKUP, &error));
    std::vector<Notice> notices = keeper.AtStart();
    CHECK(notices.size() == 1 && !notices[0].isProblem && notices[0].text.find("music/a.ogg") != std::string::npos);
    CHECK(ReadTree("same/data") == expected && !keeper.NeedsWork());
    CHECK(RemoveTree("same/data"));
    Staged staged;
    CHECK(keeper.StageImport("same/backups/" + BACKUP, &staged, &error) && staged.files == 2 && staged.left.size() == 1);
    CHECK(keeper.RequestImport(staged, true, &error) && !HasProblem(keeper.AtStart()) && ReadTree("same/data") == expected);
#endif
}

/** A file that can never be put in place: said before anything is changed. The change would otherwise be made in part,
 *  and be tried again without end. */
void TestBlocked() {
    CHECK(RemoveTree("blocked"));
    PutTree("blocked/data", {{"a.sav", "S-now-E"}, {"mods", "a file"}});
    const Tree now = ReadTree("blocked/data");
    Keeper keeper(GetFolders("blocked"), GetRules());
    std::string error;
    MakeZip("blocked/backups/" + BACKUP, {{"a.sav", "S-then-E"}, {"mods/deep/one.txt", "x"}});
    CHECK(keeper.RequestRestore(BACKUP, &error) && HasProblem(keeper.AtStart()));
    CHECK(ReadTree("blocked/data") == now && !keeper.NeedsWork());
#ifdef _WIN32
    CHECK(RemoveTree("blocked"));
    PutTree("blocked/data", {{"a.sav", "S-now-E"}});
    Put("blocked/data/settings.txt", "a=1");
    MakeZip("blocked/backups/" + BACKUP, {{"a.sav", "S-then-E"}, {"settings.txt", "a=2"}});
    const auto writes = std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write;
    std::filesystem::permissions("blocked/data/settings.txt", writes, std::filesystem::perm_options::remove);
    CHECK(keeper.RequestRestore(BACKUP, &error) && HasProblem(keeper.AtStart()));
    CHECK(ReadAll("blocked/data/a.sav") == "S-now-E" && !keeper.NeedsWork());
    std::filesystem::permissions("blocked/data/settings.txt", writes, std::filesystem::perm_options::add);
    CHECK(keeper.RequestRestore(BACKUP, &error) && !HasProblem(keeper.AtStart()) && ReadAll("blocked/data/a.sav") == "S-then-E");
#endif
}

/** The player gives a move up: what a restore still has to put in place stays. */
void TestDropped() {
    CHECK(RemoveTree("dropped"));
    PutTree("dropped/data", MINE);
    Keeper keeper(GetFolders("dropped"), GetRules());
    std::string first, error;
    Staged staged;
    CHECK(keeper.BackUp("mine", &first, &error));
    Put("dropped/data/us/1.sav", "S-later-E");
    CHECK(keeper.RequestRestore(first, &error));
    SetFault([](Action action, const std::string& path) { return action != ACTION_RENAME || !EndsWith(path, "data/us/1.sav"); });
    CHECK(HasProblem(keeper.AtStart()));
    SetFault(nullptr);
    CHECK(!keeper.StageImport("move.zip", &staged, &error));
    keeper.DropStaging();
    CHECK(!HasProblem(keeper.AtStart()) && ReadTree("dropped/data") == MINE && !keeper.NeedsWork());
    // a move asked for, then given up
    CHECK(keeper.StageImport("move.zip", &staged, &error) && keeper.RequestImport(staged, true, &error));
    keeper.DropStaging();
    CHECK(!keeper.NeedsWork() && keeper.AtStart().empty() && ReadTree("dropped/data") == MINE);
#ifdef _WIN32
    // what waited before can't be removed: not mixed with the new files
    CHECK(keeper.StageImport("move.zip", &staged, &error));
    FILE* file = fopen((GetFolders("dropped").staging + "/jp/1.sav").c_str(), "rb");
    CHECK(file != nullptr && !keeper.StageImport("move.zip", &staged, &error) && !error.empty());
    CHECK(keeper.RequestRestore(first, &error) && HasProblem(keeper.AtStart()));
    fclose(file);
    CHECK(keeper.StageImport("move.zip", &staged, &error));
#endif
}

/** The folders as each system and the game write them: a backup never has the backups in it. */
void TestWaysToWrite() {
    std::vector<std::string> ends = {"", "/"};
    std::string separator = "/", error;
#ifdef _WIN32
    ends.push_back("\\");
    separator = "\\";
#endif
    for (const std::string& end : ends) {
        CHECK(RemoveTree("ways"));
        PutTree("ways/data", MINE);
        Folders folders;
        folders.data = "ways" + separator + "data" + end;
        folders.backups = "ways" + separator + "data" + separator + "Backups" + end;
        folders.work = "ways/data//work" + end;
        folders.staging = "ways/data" + separator + "staging" + end;
        Keeper keeper(folders, GetRules());
        std::string first, second;
        Put("ways/data/work/x.txt", "x");
        Put("ways/data/staging/x.txt", "x");
        CHECK(keeper.BackUp("one", &first, &error) && keeper.BackUp("two", &second, &error));
        CHECK(ReadBackup("ways/data", second, "Backups") == MINE);
    }
}

/** A file in use at many starts: the backup of what was there before the restore isn't pushed out. */
void TestManyStarts() {
    CHECK(RemoveTree("many"));
    PutTree("many/data", MINE);
    Keeper keeper(GetFolders("many"), GetRules());
    std::string first, error;
    CHECK(keeper.BackUp("mine", &first, &error));
    Put("many/data/both/2.sav", "S-years-E");
    Put("many/data/us/1.sav", "S-later-E");
    CHECK(keeper.RequestRestore(first, &error));
    SetFault([](Action action, const std::string& path) { return action != ACTION_RENAME || !EndsWith(path, "data/us/1.sav"); });
    CHECK(HasProblem(keeper.AtStart()));
    for (int i = 0; i < 4; i++) {
        Put("many/data/us/2.sav", "S-more-E");
        CHECK(Remove("many/data/us/1.sav"));
        SetFault(nullptr);
        Put("many/data/us/1.sav", "S-" + std::to_string(i) + "-E");
        SetFault([](Action action, const std::string& path) { return action != ACTION_RENAME || !EndsWith(path, "data/us/1.sav"); });
        CHECK(HasProblem(keeper.AtStart()));
    }
    SetFault(nullptr);
    CHECK(!HasProblem(keeper.AtStart()) && CountBackups(&keeper, "before-finish") == 2);
    const std::string before = FindBackup(&keeper, "before-restore");
    CHECK(!before.empty() && ReadBackup("many", before).at("both/2.sav") == "S-years-E");
}

/** "Keep mine" is also for a file that was the same, or not there, when the move was looked at and was played since. */
void TestKeepsMine() {
    CHECK(RemoveTree("keep"));
    PutTree("keep/data", MINE);
    Put("keep/data/jp/1.sav", "S-jp-E");
    Keeper keeper(GetFolders("keep"), GetRules());
    Staged staged;
    std::string error;
    CHECK(keeper.StageImport("move.zip", &staged, &error) && staged.conflicts.size() == 2 && keeper.RequestImport(staged, false, &error));
    Put("keep/data/jp/1.sav", "S-played-since-E");
    CHECK(!HasProblem(keeper.AtStart()) && ReadAll("keep/data/jp/1.sav") == "S-played-since-E");
    CHECK(ReadBackup("keep", FindBackup(&keeper, "moved-from-jp")).at("jp/1.sav") == "S-jp-E");
}

/** A second backup asked for while the first is written, in the same second: each has a file of its own. */
void TestTwoAtOnce() {
    CHECK(RemoveTree("two"));
    PutTree("two/data", MINE);
    Keeper keeper(GetFolders("two"), GetRules());
    std::string first, second, error;
    bool isAsked = false, ok = false;
    CHECK(keeper.BackUp("x", &first, &error, [&](Step, int percent) {
        if (percent > 0 && !isAsked) {
            isAsked = true;
            ok = keeper.BackUp("x", &second, &error);
        }
    }));
    CHECK(isAsked && ok && first != second && ReadBackup("two", first) == MINE && ReadBackup("two", second) == MINE);
}

/** A link to a folder is never followed: not into a backup, and not by a removal. */
void TestLinks() {
    CHECK(RemoveTree("links"));
    Put("links/away/keep.sav", "S-keep-E");
    PutTree("links/data", MINE);
    std::error_code error;
    std::filesystem::create_directory_symlink(std::filesystem::absolute("links/away"), "links/data/link", error);
    if (error) {
        printf("(no links can be made here: not tested)\n");
        return;
    }
    CHECK(IsLink("links/data/link") && !IsLink("links/data/us") && ReadTree("links/data") == MINE);
    CHECK(RemoveTree("links/data") && ReadAll("links/away/keep.sav") == "S-keep-E");
}

}  // namespace

int main() {
    TestPlaces();
    TestPortable();
    TestFirstBackup();
    TestRestore();
    TestImport();
    TestOddNames();
    TestFailingDisk();
    TestPlayedOn();
    TestJournals();
    TestSameNames();
    TestBlocked();
    TestDropped();
    TestWaysToWrite();
    TestManyStarts();
    TestKeepsMine();
    TestTwoAtOnce();
    TestLinks();
    return Finish();
}
