// The game's files in a .nup file (sdk/src/fs/nup_file.cpp, packed_file.cpp).
// Argument: the folder with the files that make_nup.py made (run.sh).
#include <string.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "../../sdk/src/fs/sha256.h"
#include "check.h"
#include "pce/rom_files.h"

namespace files = pce::files;
namespace stdfs = std::filesystem;
typedef std::vector<uint8_t> Bytes;

static Bytes Load(const stdfs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

static void Store(const stdfs::path& path, const Bytes& bytes) {
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

static std::shared_ptr<files::RomFiles> Open(const stdfs::path& game, const stdfs::path& update = {}) {
    files::RomProblem problem;
    const auto opened = files::RomFiles::Open({game.u8string(), update.u8string()}, &problem);
    CHECK((opened != nullptr) == (problem == files::ROM_FINE));
    return opened;
}

static std::string Get(files::RomFiles& game, const std::string& path) {
    Bytes bytes;
    return game.Read(path, &bytes) ? std::string(bytes.begin(), bytes.end()) : "<none>";
}

static void ForAll(files::RomFiles& game, const std::string& folder, const std::function<void(const std::string&, int64_t)>& work) {
    std::vector<files::RomEntry> entries;
    CHECK(game.List(folder, &entries));
    for (const files::RomEntry& entry : entries) {
        const std::string path = folder.empty() ? entry.name : folder + "/" + entry.name;
        entry.isFolder ? ForAll(game, path, work) : work(path, entry.size);
    }
}

static void TestContents(const stdfs::path& at) {
    for (const char* name : {"small.nup", "raw.nup", "big.nup"}) {
        const auto nup = Open(at / name), folder = Open(at / (strcmp(name, "big.nup") == 0 ? "big" : "small"));
        CHECK(files::IsRomContainer((at / name).u8string()) && !files::IsGamePackage((at / name).u8string()));
        if (nup == nullptr) {
            continue;
        }
        int count = 0, same = 0;
        ForAll(*folder, "", [&](const std::string& path, int64_t size) {
            Bytes one, two;
            count++;
            same += folder->Read(path, &one) && nup->Read(path, &two) && one == two && nup->GetSize(path) == size;
        });
        CHECK(count >= 3 && same == count);
        int listed = 0;
        ForAll(*nup, "", [&](const std::string&, int64_t) { listed++; });
        CHECK(listed == count);
        CHECK(!nup->HasFile("main") && !nup->HasFolder("exefs") && !nup->HasFolder("romfs"));
    }
    CHECK(Get(*Open(at / "small.nup"), "A/ONE.TXT") == "one");
}

static void TestUpdates(const stdfs::path& at) {
    const auto look = [&](const char* game, const char* update) {
        const auto opened = Open(at / game, *update != '\0' ? at / update : stdfs::path());
        CHECK(opened != nullptr);
        if (opened == nullptr) {
            return;
        }
        CHECK(Get(*opened, "a/one.txt") == "newer one");
        CHECK(Get(*opened, "a/new.txt") == "new" && Get(*opened, "only/here.txt") == "here");
        CHECK(Get(*opened, "a/deep/two.txt") == "two two" && Get(*opened, "z.txt") == "last" && Get(*opened, "Font/Main.bin") == "hello rom");
        std::vector<files::RomEntry> entries;
        CHECK(opened->List("a", &entries) && entries.size() == 3);
    };
    look("both.nup", "");
    for (const char* game : {"small", "small.bin", "small.nup", "raw.nup"}) {
        for (const char* update : {"update", "update.bin", "update.nup"}) {
            look(game, update);
        }
    }
    const auto alone = Open(at / "update.nup");
    CHECK(alone != nullptr && Get(*alone, "a/one.txt") == "newer one" && !alone->HasFile("z.txt"));
    CHECK(Open(at / "addon.nup") == nullptr);
    CHECK(Get(*Open(at / "small.nup", at / "addon.nup"), "a/one.txt") == "one");
}

static void TestJumps(const stdfs::path& at) {
    const auto nup = Open(at / "big.nup");
    for (const char* name : {"sound/large.bin", "sound/middle.bin", "small.bin"}) {
        const Bytes whole = Load(at / "big" / name);
        const auto same = [&whole](files::RomFile& file, int64_t offset, size_t size) {
            Bytes bytes(size + 1);
            const size_t wanted = std::min<size_t>(size, whole.size() - static_cast<size_t>(offset));
            return file.ReadAt(offset, bytes.data(), size) == static_cast<int64_t>(wanted) && memcmp(bytes.data(), &whole[static_cast<size_t>(offset)], wanted) == 0;
        };
        // From the beginning to the end in pieces, as the game reads a film.
        const auto first = nup->OpenFile(name);
        bool isSame = first != nullptr;
        for (size_t offset = 0; isSame && offset < whole.size(); offset += 100000) {
            isSame = same(*first, static_cast<int64_t>(offset), 100000);
        }
        CHECK(isSame);
        // Here and there, by several at once, with the same file open twice.
        const auto second = nup->OpenFile(name);
        std::atomic<int> wrong{0};
        std::vector<std::thread> threads;
        for (uint32_t t = 0; t < 4; t++) {
            threads.emplace_back([&, t] {
                uint32_t random = t * 7919 + 1;
                for (int i = 0; i < 60; i++) {
                    random = random * 1664525 + 1013904223;
                    const size_t size = i % 10 == 0 ? 1500000 : 1 + (random >> 8) % 70000;
                    wrong += !same(t % 2 == 0 ? *first : *second, static_cast<int64_t>((random >> 4) % whole.size()), size);
                }
            });
        }
        for (std::thread& thread : threads) {
            thread.join();
        }
        CHECK(wrong == 0);
        uint8_t byte;
        CHECK(first->ReadAt(static_cast<int64_t>(whole.size()), &byte, 1) == 0 && first->ReadAt(-1, &byte, 1) == 0);
        CHECK(same(*second, static_cast<int64_t>(whole.size()) - 1, 5) && same(*second, 0, 5));
    }
    // Closed while it still goes through the file.
    for (int i = 0; i < 5; i++) {
        const auto file = nup->OpenFile("sound/large.bin");
        uint8_t byte;
        CHECK(file->ReadAt(30 << 20, &byte, 1) == 1);
    }
}

static uint64_t Number(const Bytes& bytes, size_t at) {
    uint64_t value = 0;
    memcpy(&value, &bytes[at], 8);
    return value;
}

static void SetNumber(Bytes* bytes, size_t at, uint64_t value, size_t size) { memcpy(&(*bytes)[at], &value, size); }

/** Makes the sum of the list right again, so that what is wrong in it has to be found. */
static void Sign(Bytes* bytes) { pce::fs::GetSha256(&(*bytes)[0x80], static_cast<size_t>(Number(*bytes, 0x10)), &(*bytes)[0x18]); }

static void TestDamage(const stdfs::path& at) {
    const stdfs::path place = at / "damaged.nup";
    const Bytes whole = Load(at / "both.nup");
    const auto with = [&](const std::function<void(Bytes*)>& change, bool isSigned = true) {
        Bytes bytes = whole;
        change(&bytes);
        if (isSigned) {
            Sign(&bytes);
        }
        Store(place, bytes);
        files::RomProblem problem;
        files::RomFiles::Open({place.u8string(), ""}, &problem);
        return problem;
    };
    const auto isRefused = [&](const std::function<void(Bytes*)>& change) { return with(change) == files::ROM_DAMAGED; };
    CHECK(with([](Bytes*) {}, false) == files::ROM_FINE);
    CHECK(with([](Bytes* b) { (*b)[0] = 'X'; }) == files::ROM_OTHER_KIND);
    CHECK(with([](Bytes* b) { b->resize(0x7f); }, false) == files::ROM_OTHER_KIND);
    CHECK(with([](Bytes* b) { b->pop_back(); }, false) == files::ROM_DAMAGED);
    CHECK(with([](Bytes* b) { b->resize(0x80); }, false) == files::ROM_DAMAGED);
    CHECK(with([](Bytes* b) { (*b)[0x90] ^= 1; }, false) == files::ROM_DAMAGED);  // the list's sum
    const size_t list = 0x80, packages = list + 0x30, packageCount = 4;
    const size_t folders = packages + packageCount * 0x40, names = list + static_cast<size_t>(Number(whole, list + 0x18));
    const size_t folderCount = static_cast<size_t>(Number(whole, list + 8)), fileCount = static_cast<size_t>(Number(whole, list + 0x10));
    const size_t entries = folders + folderCount * 0x18, children = entries + fileCount * 0x50;
    for (const uint64_t value : {uint64_t(1), uint64_t(whole.size()), ~0ull, ~0ull - 0x7f}) {
        for (const size_t field : {0x08, 0x38, 0x40}) {
            CHECK(with([&](Bytes* b) { SetNumber(b, field, field == 0x40 && value == whole.size() ? 0 : value == whole.size() ? value + 16 : value, 8); }, false) == files::ROM_DAMAGED);
        }
        CHECK(with([&](Bytes* b) { SetNumber(b, 0x10, value, 8); }, false) == files::ROM_DAMAGED);
        for (const size_t field : {0x08, 0x10, 0x18, 0x20}) {
            CHECK(isRefused([&](Bytes* b) { SetNumber(b, list + field, value, 8); }));
        }
    }
    CHECK(isRefused([](Bytes* b) { SetNumber(b, 0x4c, 1, 4); }));                         // a flag of a later version
    CHECK(isRefused([](Bytes* b) { SetNumber(b, 0x48, 0, 4); }) && isRefused([](Bytes* b) { SetNumber(b, 0x48, 3, 4); }));
    CHECK(isRefused([&](Bytes* b) { (*b)[packages + 0x18] = 5; }) && isRefused([&](Bytes* b) { (*b)[packages + 0x19] = 2; }));
    CHECK(isRefused([&](Bytes* b) { (*b)[packages + 0x18] = 0; }));                       // a second game
    for (const size_t field : {0x08, 0x0c, 0x10}) {
        CHECK(isRefused([&](Bytes* b) { SetNumber(b, packages + field, folderCount, 4); }));
    }
    for (size_t i = 0; i < folderCount; i++) {
        CHECK(isRefused([&](Bytes* b) { SetNumber(b, folders + i * 0x18, names, 4); }));
        CHECK(isRefused([&](Bytes* b) { SetNumber(b, folders + i * 0x18 + 0xc, 0xffffffff, 4); }));
    }
    for (size_t i = 0; i < fileCount; i++) {
        const size_t entry = entries + i * 0x50;
        CHECK(isRefused([&](Bytes* b) { (*b)[entry + 0x40] = 2; }) && isRefused([&](Bytes* b) { (*b)[entry + 0x41] = 1; }));
        CHECK(isRefused([&](Bytes* b) { SetNumber(b, entry + 0x18, ~0ull, 8); }) && isRefused([&](Bytes* b) { SetNumber(b, entry + 0x08, 1ull << 40, 8); }));
        CHECK(Number(whole, entry + 0x18) == 0 || isRefused([&](Bytes* b) { SetNumber(b, entry + 0x10, 0x80, 8); }));
        CHECK(Number(whole, entry + 0x18) == 0 || isRefused([&](Bytes* b) { SetNumber(b, entry + 0x10, ~0ull, 8); }));
    }
    // The game's own list: a folder in itself, in a circle, and names that lead elsewhere.
    uint32_t game = 0;
    memcpy(&game, &whole[packages + 2 * 0x40 + 0x10], 4);
    uint32_t firstChild = 0;
    memcpy(&firstChild, &whole[folders + game * 0x18 + 8], 4);
    CHECK(isRefused([&](Bytes* b) { SetNumber(b, children + firstChild * 4, game, 4); }));
    CHECK(isRefused([&](Bytes* b) { SetNumber(b, children + firstChild * 4, folderCount + fileCount, 4); }));
    CHECK(isRefused([&](Bytes* b) { memcpy(&(*b)[children + firstChild * 4], &(*b)[children + firstChild * 4 + 4], 4); }));
    for (const char* name : {"..", ".", "/", "\\", "x/"}) {
        CHECK(isRefused([&](Bytes* b) {
            memcpy(&(*b)[names], name, strlen(name));
            uint32_t child = 0;
            memcpy(&child, &(*b)[children + firstChild * 4], 4);
            const size_t entry = child < folderCount ? folders + child * 0x18 : entries + (child - folderCount) * 0x50;
            SetNumber(b, entry, 0, 4);
            SetNumber(b, entry + 4, strlen(name), 4);
        }));
    }

    uint32_t random = 1;
    int fine = 0;
    for (int i = 0; i < 6000; i++) {
        const files::RomProblem problem = with([&](Bytes* b) {
            for (int n = 0; n < 1 + i % 3; n++) {
                random = random * 1664525 + 1013904223;
                (*b)[0x80 + (random >> 8) % (b->size() - 0x80)] = static_cast<uint8_t>(random >> 24);
            }
        });
        if (problem == files::ROM_FINE) {
            fine++;
            const auto opened = files::RomFiles::Open({place.u8string(), ""});
            ForAll(*opened, "", [&](const std::string& path, int64_t) {
                Bytes bytes;
                opened->Read(path, &bytes);
            });
        }
    }
    printf("  of 6000 .nup files with random damage %d could still be opened\n", fine);
    CHECK(fine > 100 && fine < 5900);
}

/** Damage in what is packed: an error, never a crash, and what is right elsewhere is still read. */
static void TestPackedDamage(const stdfs::path& at) {
    const stdfs::path place = at / "damaged.nup";
    const Bytes whole = Load(at / "big.nup");
    uint32_t random = 5;
    int failed = 0;
    for (int i = 0; i < 30; i++) {
        Bytes bytes = whole;
        const size_t blobs = static_cast<size_t>(Number(whole, 0x38));
        for (int n = 0; n < 3; n++) {  // (long enough to hit where a block begins: the middle of one may be anything)
            random = random * 1664525 + 1013904223;
            const size_t place = blobs + (random >> 4) % (bytes.size() - blobs);
            memset(&bytes[place], static_cast<int>(random >> 24), std::min<size_t>(200000, bytes.size() - place));
        }
        Store(place, bytes);
        const auto opened = Open(place);
        for (const char* name : {"sound/large.bin", "sound/middle.bin", "small.bin"}) {
            const auto file = opened->OpenFile(name);
            Bytes part(50000);
            CHECK(file != nullptr);
            for (const double offset : {0.0, 0.9, 0.3}) {
                failed += file->ReadAt(static_cast<int64_t>(offset * static_cast<double>(file->GetSize())), part.data(), part.size()) < 0;
            }
        }
    }
    printf("  of 270 reads in damaged packed files %d were refused\n", failed);
    CHECK(failed > 0);
    std::error_code error;
    stdfs::remove(place, error);
}

int main(int argc, char** argv) {
    if (argc != 2) {
        printf("test_nup: give the folder with the files (run.sh does)\n");
        return 1;
    }
    const stdfs::path at = stdfs::u8path(argv[1]);
    uint8_t hash[32];
    pce::fs::GetSha256(reinterpret_cast<const uint8_t*>("abc"), 3, hash);
    CHECK(memcmp(hash, "\xba\x78\x16\xbf\x8f\x01\xcf\xea", 8) == 0);  // FIPS 180-4's example
    TestContents(at);
    TestUpdates(at);
    TestJumps(at);
    TestDamage(at);
    TestPackedDamage(at);
    return Report("test_nup");
}
