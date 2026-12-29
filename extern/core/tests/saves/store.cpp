#include "pcc/saves.h"

#include <chrono>
#include <filesystem>

#include "helper.h"
#include "pcc/file.h"

#ifdef _WIN32
#include <share.h>
#endif

namespace {

const std::string NAME = "slot 1.sav";

/** Good saves begin with "S" and end with "E". */
std::string CheckSave(const std::string&, const Bytes& bytes) {
    return bytes.size() >= 2 && bytes.front() == 'S' && bytes.back() == 'E' ? "" : "it isn't a whole save";
}

Bytes Make(const std::string& text) { return Bytes(text.begin(), text.end()); }

Store::Options GetOptions(const std::string& root) {
    Store::Options options;
    options.folder = root + "/saves";
    options.backups = root + "/backups";
    options.keep = 3;
    options.backupSeconds = 0;
    options.check = CheckSave;
    return options;
}

/** Sets the time a file was written: some seconds from now. */
void SetAge(const std::string& path, int seconds) {
    std::filesystem::last_write_time(ToPath(path), std::filesystem::file_time_type::clock::now() + std::chrono::seconds(seconds));
}

std::string Read(Store* store, const std::string& name = NAME) {
    Bytes bytes;
    return store->Read(name, &bytes) == READ_GOOD ? std::string(bytes.begin(), bytes.end()) : "(none)";
}

std::string ReadBackup(const std::string& root, const Backup& backup) { return ReadAll(root + "/backups/" + backup.file); }

void TestReadAndWrite() {
    Store store(GetOptions("rw"));
    Bytes bytes;
    std::string error;
    CHECK(store.Read(NAME, &bytes, &error) == READ_MISSING && !error.empty());
    CHECK(store.Save(NAME, Make("S1E"), &error) && Read(&store) == "S1E" && store.ListBackups(NAME).empty());
    CHECK(store.Save(NAME, Make("S2E"), &error) && Read(&store) == "S2E" && store.ListBackups(NAME).size() == 1);
    CHECK(!store.Save(NAME, Bytes(), &error) && Read(&store) == "S2E");  // nothing is never a save

    Put("rw/saves/" + NAME, "S2");
    CHECK(store.Read(NAME, &bytes, &error) == READ_DAMAGED && bytes == Make("S2") && !error.empty());
    Put("rw/saves/" + NAME, "");
    CHECK(store.Read(NAME, &bytes, &error) == READ_DAMAGED);
    CHECK(MakeFolders("rw/saves/folder.sav") && store.Read("folder.sav", &bytes, &error) == READ_UNREADABLE);

    for (const char* name : {"", "../x.sav", "a/b.sav", "a\\b.sav", "C:x.sav", "aux.sav", "x.sav ", ".."}) {
        CHECK(store.Read(name, &bytes, &error) == READ_MISSING && !store.Save(name, Make("SE"), &error) &&
              !store.Replace(name, Make("SE"), &error) && !store.BackUp(name, &error) && store.ListBackups(name).empty());
    }
}

void TestReplace() {
    Store store(GetOptions("replace"));
    std::string error;
    CHECK(store.Save(NAME, Make("S-mine-E")));
    CHECK(!store.Replace(NAME, Make("S-cut"), &error) && !error.empty() && Read(&store) == "S-mine-E");
    CHECK(store.ListBackups(NAME).empty());
    CHECK(store.Replace(NAME, Make("S-other-E"), &error) && Read(&store) == "S-other-E");
    const std::vector<Backup> backups = store.ListBackups(NAME);
    CHECK(backups.size() == 1 && ReadBackup("replace", backups[0]) == "S-mine-E");

    // no room for the backup (a file is where its folder should be): not replaced; but the player can still save
    Store::Options options = GetOptions("replace");
    options.backups = "replace/blocked";
    Put(options.backups, "a file");
    Store blocked(options);
    CHECK(!blocked.Replace(NAME, Make("S-third-E"), &error) && !error.empty() && Read(&blocked) == "S-other-E");
    CHECK(blocked.Save(NAME, Make("S-on-E"), &error) && Read(&blocked) == "S-on-E");
}

void TestLimit() {
    Store store(GetOptions("limit"));
    const std::string path = "limit/saves/" + NAME;
    Put("limit/backups/slot 1 my own copy.sav", "mine");
    Put("limit/backups/slot 1 (sync folder) 2020-01-01 00.00.00.sav", "mine");
    Put("limit/backups/slot 1 2020-01-01 00.00.00.sav.txt", "mine");
    CHECK(store.Save("slot 1 b.sav", Make("S-b-E")) && store.BackUp("slot 1 b.sav"));
    for (int i = 0; i < 6; i++) {
        CHECK(store.Save(NAME, Make("S" + std::to_string(i) + "E")));
        SetAge(path, (i - 10) * 60);
    }
    std::vector<Backup> backups = store.ListBackups(NAME);
    CHECK(backups.size() == 3 && ReadBackup("limit", backups[0]) == "S4E" && ReadBackup("limit", backups[2]) == "S2E");
    CHECK(backups[0].date.size() == 19 && backups[0].date > backups[1].date);
    CHECK(ReadTree("limit/backups").size() == 3 + 3 + 1);  // the other files, and the other save's

    // the oldest is restored: it isn't the one that goes for the backup made first
    std::string error;
    CHECK(store.Restore(NAME, backups[2].file, &error) && Read(&store) == "S2E");
    const std::vector<Backup> after = store.ListBackups(NAME);
    CHECK(after.size() == 3 && ReadBackup("limit", after[0]) == "S5E" && after[2].file == backups[2].file);
    CHECK(store.Restore(NAME, after[0].file, &error) && Read(&store) == "S5E");  // undone

    // the clock set back: the backup just made is the oldest, and stays
    CHECK(store.Save(NAME, Make("S-early-E")));
    SetAge(path, -100000);
    CHECK(store.BackUp(NAME, &error));
    backups = store.ListBackups(NAME);
    CHECK(backups.size() == 3 && ReadBackup("limit", backups.back()) == "S-early-E");

    // two states of one second are two backups, the same state is one
    Store::Options options = GetOptions("second");
    options.keep = 0;
    Store many(options);
    const auto time = std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
    for (const char* save : {"SaE", "SaE", "SbE", "SaE", "ScE"}) {
        Put("second/saves/" + NAME, save);
        std::filesystem::last_write_time(ToPath("second/saves/" + NAME), time);
        CHECK(many.BackUp(NAME, &error));
    }
    backups = many.ListBackups(NAME);
    CHECK(backups.size() == 3 && backups[0].number == 3 && ReadBackup("second", backups[0]) == "ScE" &&
          ReadBackup("second", backups[2]) == "SaE");
    // with 0 kept, Save makes none and none are taken away
    CHECK(many.Save(NAME, Make("SdE")) && many.ListBackups(NAME).size() == 3);
    CHECK(many.Replace(NAME, Make("SeE")) && many.ListBackups(NAME).size() == 4);
}

void TestSeveralWrites() {
    Store::Options options = GetOptions("several");
    options.backupSeconds = 1000;
    Store store(options);
    Put("several/saves/" + NAME, "S-before-E");
    for (const char* part : {"S-half", "S-half-more", "S-all-E"}) {
        CHECK(store.Save(NAME, Make(part)));
    }
    const std::vector<Backup> backups = store.ListBackups(NAME);
    CHECK(backups.size() == 1 && ReadBackup("several", backups[0]) == "S-before-E");
    // a save brought in, or a backup put back, is a state of its own: the game's next write keeps it, however soon
    CHECK(store.Replace(NAME, Make("S-brought-E")) && store.Save(NAME, Make("S-on-E")));
    CHECK(store.Restore(NAME, backups[0].file) && store.BackUp(NAME) && store.Save(NAME, Make("S-further-E")));
    bool isKept = false;
    for (const Backup& backup : store.ListBackups(NAME)) {
        isKept = isKept || ReadBackup("several", backup) == "S-brought-E";
    }
    CHECK(isKept);
}

/** More than Read would take back isn't written over the save there. */
void TestTooLarge() {
    Store::Options options = GetOptions("large");
    options.maxBytes = 10;
    Store store(options);
    std::string error;
    CHECK(store.Save(NAME, Make("S-ten-by-E"), &error) && Read(&store) == "S-ten-by-E");
    CHECK(!store.Save(NAME, Make("S-eleven--E"), &error) && !error.empty() && Read(&store) == "S-ten-by-E");
}

void TestDamagedBackup() {
    Store store(GetOptions("damaged"));
    std::string error;
    CHECK(store.Save(NAME, Make("S1E")) && store.Save(NAME, Make("S2E")));
    const std::vector<Backup> backups = store.ListBackups(NAME);
    CHECK(backups.size() == 1);
    for (const char* text : {"", "S", "S1"}) {
        Put("damaged/backups/" + backups[0].file, text);
        CHECK(!store.Restore(NAME, backups[0].file, &error) && !error.empty() && Read(&store) == "S2E");
    }
    CHECK(Remove("damaged/backups/" + backups[0].file) && !store.Restore(NAME, backups[0].file, &error));
    CHECK(!store.Restore(NAME, NAME, &error) && !store.Restore(NAME, "../saves/" + NAME, &error) && Read(&store) == "S2E");
    // the save here is damaged: a backup is what the player needs then
    CHECK(store.Save(NAME, Make("S3E")));
    Put("damaged/saves/" + NAME, "S4");
    CHECK(store.Restore(NAME, store.ListBackups(NAME)[0].file, &error) && Read(&store) == "S2E");
}

/** Ends the program, or fills the disk, at each step of each function: the save is the old or the new one, whole, and
 *  what was replaced is in a backup. */
void TestFailingDisk() {
    const std::string mine = "S-mine-E", other = "S" + std::string(5000, 'o') + "E", path = "fail/saves/" + NAME;
    const auto time = std::filesystem::file_time_type::clock::now() - std::chrono::hours(2);
    for (const Ending ending : ENDINGS) {
        for (int kind = 0; kind < 3; kind++) {  // Save, Replace, Restore
            for (int n = 0;; n++) {
                CHECK(RemoveTree("fail"));
                const std::string backup = "slot 1 2026-01-02 03.04.05.sav";
                Put("fail/backups/" + backup, other);
                Put(path, mine);
                std::filesystem::last_write_time(ToPath(path), time);
                std::string error;
                bool ok, hasFailed;
                {
                    Store store(GetOptions("fail"));
                    FailingDisk disk(ending, n);
                    ok = kind == 0   ? store.Save(NAME, Make(other), &error)
                         : kind == 1 ? store.Replace(NAME, Make(other), &error)
                                     : store.Restore(NAME, backup, &error);
                    hasFailed = disk.hasFailed;
                }
                Store store(GetOptions("fail"));
                const std::string now = Read(&store);
                CHECK(now == (ok ? other : mine));
                CHECK(ok || !error.empty());
                CHECK(!hasFailed ? ok : !ok || kind == 0);
                bool isKept = now == mine;
                for (const Backup& each : store.ListBackups(NAME)) {
                    const std::string text = ReadBackup("fail", each);
                    CHECK(text == mine || text == other);  // never a part of one
                    isKept = isKept || text == mine;
                }
                CHECK(isKept || kind == 0);
                CHECK(store.Replace(NAME, Make("S-next-E")) && Read(&store) == "S-next-E");  // what is left does no harm
                if (!hasFailed) {
                    break;
                }
            }
        }
    }
}

/** A real one: another program has the file open. */
void TestLockedFile() {
#ifdef _WIN32
    Store store(GetOptions("locked"));
    const std::string path = "locked/saves/" + NAME;
    Bytes bytes;
    std::string error;
    CHECK(store.Save(NAME, Make("S1E")));
    // open for reading: it can be read and backed up, but no file can take its place
    FILE* file = fopen(path.c_str(), "rb");
    CHECK(file != nullptr && !store.Save(NAME, Make("S2E"), &error) && !error.empty());
    CHECK(!store.Replace(NAME, Make("S2E"), &error) && Read(&store) == "S1E" && Look(path + ".tmp") == THERE_NOTHING);
    fclose(file);
    // open for itself alone: it is there, and that is said
    file = _fsopen(path.c_str(), "rb", _SH_DENYRW);
    CHECK(file != nullptr && store.Read(NAME, &bytes, &error) == READ_UNREADABLE);
    CHECK(!store.Replace(NAME, Make("S2E"), &error) && !store.BackUp(NAME, &error) && !store.Save(NAME, Make("S2E"), &error));
    fclose(file);
    CHECK(Read(&store) == "S1E" && store.Save(NAME, Make("S2E"), &error) && Read(&store) == "S2E");
#endif
}

void TestImportAndExport() {
    // a made-up "card": "CARD" and the saves in it, a line "NAME=BYTES" each
    const Reader reader = [](const Bytes& file) {
        std::vector<Found> found;
        std::string text(file.begin(), file.end());
        for (size_t at = text.compare(0, 5, "CARD\n") == 0 ? 5 : text.size(); at < text.size();) {
            const size_t is = text.find('=', at), end = text.find('\n', at);
            found.push_back({text.substr(at, is - at), Make(text.substr(is + 1, end - is - 1))});
            at = end + 1;
        }
        return found;
    };
    std::vector<Found> found;
    std::string error;
    Put("import/card", "CARD\na.sav=S1E\nb.sav=S2E\na.sav=S3E\n");
    Put("import/other", "none");
    CHECK(FindSaves("import/card", 1000, reader, &found, &error) && found.size() == 2);
    CHECK(found[0].name == "b.sav" && found[1].name == "a.sav" && found[1].bytes == Make("S3E"));  // the last one counts
    CHECK(!FindSaves("import/other", 1000, reader, &found, &error) && !FindSaves("import/none", 1000, reader, &found, &error));
    CHECK(!FindSaves("import/card", 10, reader, &found, &error) && found.size() == 2);
    Store store(GetOptions("import"));
    for (const Found& each : found) {
        CHECK(store.Replace(each.name, each.bytes));
    }
    CHECK(Read(&store, "a.sav") == "S3E" && store.Export("a.sav", "import/copy.bin", &error) && ReadAll("import/copy.bin") == "S3E");
    CHECK(!store.Export("none.sav", "import/copy.bin", &error) && ReadAll("import/copy.bin") == "S3E");
}

}  // namespace

int main() {
    for (const char* folder : {"rw", "replace", "limit", "second", "several", "large", "damaged", "fail", "locked", "import"}) {
        CHECK(RemoveTree(folder));
    }
    TestReadAndWrite();
    TestReplace();
    TestLimit();
    TestSeveralWrites();
    TestTooLarge();
    TestDamagedBackup();
    TestFailingDisk();
    TestLockedFile();
    TestImportAndExport();
    return Finish();
}
