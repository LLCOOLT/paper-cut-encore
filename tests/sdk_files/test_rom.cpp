// The game's files in a folder, in a RomFS image and with an update over either (sdk/src/fs/rom_*.cpp).
// Arguments: a folder with images that make_romfs.py made (run.sh); and, to compare a real copy, FOLDER IMAGE.
#include <string.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "nn/fs/fs_Mount.h"
#include "pce/files.h"
#include "pce/rom_files.h"

namespace fs = nn::fs;
namespace files = pce::files;
namespace stdfs = std::filesystem;
typedef std::vector<uint8_t> Bytes;

static void Put(const stdfs::path& path, const std::string& data) {
    stdfs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << data;
}

static Bytes Load(const stdfs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

static void Store(const stdfs::path& path, const Bytes& bytes) {
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

static std::string Get(const char* path) {
    fs::FileHandle file;
    if (fs::OpenFile(&file, path, fs::OpenMode_Read).IsFailure()) {
        return "<none>";
    }
    int64_t size = 0;
    CHECK(fs::GetFileSize(&size, file).IsSuccess());
    std::string data(static_cast<size_t>(size), '\0');
    CHECK(fs::ReadFile(file, 0, &data[0], data.size()).IsSuccess());
    fs::CloseFile(file);
    return data;
}

static std::string ListNames(const char* path) {
    fs::DirectoryHandle folder;
    if (fs::OpenDirectory(&folder, path, 3).IsFailure()) {
        return "<none>";
    }
    std::string names;
    fs::DirectoryEntry entry;
    int64_t count = 0;
    while (fs::ReadDirectory(&count, &entry, folder, 1).IsSuccess() && count == 1) {
        names += (names.empty() ? "" : " ") + std::string(entry.name) + (entry.type == fs::DirectoryEntryType_File ? ":" + std::to_string(entry.fileSize) : "/");
    }
    fs::CloseDirectory(folder);
    return names;
}

static files::RomProblem Try(const stdfs::path& image) {
    files::RomProblem problem;
    const auto opened = files::RomFiles::Open({image.u8string(), ""}, &problem);
    CHECK((opened != nullptr) == (problem == files::ROM_FINE));
    return problem;
}

static uint64_t Number(const Bytes& bytes, size_t at, size_t size) {
    uint64_t value = 0;
    memcpy(&value, &bytes[at], size);
    return value;
}

static void SetNumber(Bytes* bytes, size_t at, uint64_t value, size_t size) { memcpy(&(*bytes)[at], &value, size); }

/** small.bin: a/one.txt "one", a/deep/two.txt "two two", Font/Main.bin, empty.txt, z.txt "last" */
static void TestImage(const stdfs::path& images) {
    const stdfs::path image = images / "small.bin";
    CHECK(files::IsRomContainer(image.u8string()) && !files::IsGamePackage(image.u8string()));
    files::SetRomDirectory(image.u8string());
    CHECK(files::HasRomFile("a/one.txt") && files::HasRomFolder("a/deep") && !files::HasRomFolder("a/one.txt") && !files::HasRomFile("a") && !files::HasRomFile("b"));
    CHECK(fs::MountRom("contents", nullptr, 0).IsSuccess());
    CHECK(Get("contents:/a/one.txt") == "one");
    CHECK(Get("contents:/a/deep/two.txt") == "two two");
    CHECK(Get("contents:/z.txt") == "last");
    CHECK(Get("contents:/empty.txt").empty());
    CHECK(Get("contents:/font/main.bin") == "hello rom");
    CHECK(Get("contents:/a") == "<none>" && Get("contents:/a/one.txt/x") == "<none>" && Get("contents:/none") == "<none>");
    CHECK(ListNames("contents:/") == "Font/ a/ empty.txt:0 z.txt:4");
    CHECK(ListNames("contents:/a") == "deep/ one.txt:3");
    CHECK(ListNames("contents:/none") == "<none>");
    fs::DirectoryEntryType type;
    CHECK(fs::GetEntryType(&type, "contents:/a").IsSuccess() && type != fs::DirectoryEntryType_File);
    CHECK(fs::GetEntryType(&type, "contents:/z.txt").IsSuccess() && type == fs::DirectoryEntryType_File);
    CHECK(fs::IsResultPathNotFound(fs::GetEntryType(&type, "contents:/a/none")));
    fs::FileHandle file;
    CHECK(fs::OpenFile(&file, "contents:/z.txt", fs::OpenMode_Write).IsFailure());
    CHECK(fs::OpenFile(&file, "contents:/a/deep/two.txt", fs::OpenMode_Read).IsSuccess());
    char buffer[64];
    size_t got = 0;
    CHECK(fs::ReadFile(&got, file, 4, buffer, sizeof(buffer)).IsSuccess() && got == 3 && memcmp(buffer, "two", 3) == 0);  // not into the next file
    CHECK(fs::ReadFile(&got, file, 8, buffer, 1).IsFailure());
    // One open file and one of each thread's own, all at once.
    std::vector<std::thread> threads;
    std::vector<int> wrong(8);
    for (int t = 0; t < 8; t++) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 1500; i++) {
                char one = 0;
                const int at = (i * 5 + t) % 7;
                wrong[t] += fs::ReadFile(file, at, &one, 1).IsFailure() || one != "two two"[at];
                wrong[t] += i % 10 == 0 && Get(t % 2 == 0 ? "contents:/a/one.txt" : "contents:/Font/Main.bin") != (t % 2 == 0 ? "one" : "hello rom");
            }
        });
    }
    int sum = 0;
    for (int t = 0; t < 8; t++) {
        threads[t].join();
        sum += wrong[t];
    }
    CHECK(sum == 0);
    // A mod's file goes before the image's.
    const std::string mod = (images / "mod.txt").u8string();
    Put(images / "mod.txt", "modded");
    files::SetRomRedirect([mod](const std::string& path, std::string* host) {
        *host = mod;
        return path == "a/one.txt" || path == "added.txt";
    });
    CHECK(Get("contents:/a/one.txt") == "modded" && Get("contents:/added.txt") == "modded" && Get("contents:/z.txt") == "last");
    files::SetRomRedirect(nullptr);
    fs::Unmount("contents");
    CHECK(fs::ReadFile(&got, file, 0, buffer, 1).IsFailure());
    fs::CloseFile(file);
}

/** far.bin: as small.bin, with z.txt's data behind 5 GB of nothing. */
static void TestFar(const stdfs::path& images) {
    const stdfs::path image = images / "far.bin";
    std::error_code error;
    CHECK(stdfs::file_size(image, error) > 5ull << 30);
    const auto opened = files::RomFiles::Open({image.u8string(), ""});
    CHECK(opened != nullptr);
    Bytes bytes;
    CHECK(opened != nullptr && opened->Read("z.txt", &bytes) && std::string(bytes.begin(), bytes.end()) == "last");
    CHECK(opened != nullptr && opened->Read("a/one.txt", &bytes) && std::string(bytes.begin(), bytes.end()) == "one");
}

static void TestDamaged(const stdfs::path& images) {
    const Bytes whole = Load(images / "small.bin");
    const stdfs::path image = images / "damaged.bin";
    const auto with = [&](const std::function<void(Bytes*)>& change) {
        Bytes bytes = whole;
        change(&bytes);
        Store(image, bytes);
        return Try(image);
    };
    const size_t folders = Number(whole, 0x18, 8), list = Number(whole, 0x38, 8);
    CHECK(with([](Bytes*) {}) == files::ROM_FINE);
    CHECK(Try(images / "gone.bin") == files::ROM_NOT_THERE);
    CHECK(with([](Bytes* b) { b->clear(); }) == files::ROM_OTHER_KIND);
    CHECK(with([](Bytes* b) { b->resize(0x4f); }) == files::ROM_OTHER_KIND);
    CHECK(with([](Bytes* b) { (*b)[0] = 0x28; }) == files::ROM_OTHER_KIND);  // a 3DS game's
    CHECK(with([](Bytes* b) { memcpy(b->data(), "PFS0", 4); }) == files::ROM_OTHER_KIND && files::IsGamePackage(image.u8string()));
    CHECK(with([](Bytes* b) { memcpy(b->data(), "XXXX", 4); memcpy(b->data() + 0x100, "HEAD", 4); }) == files::ROM_OTHER_KIND && files::IsGamePackage(image.u8string()));
    CHECK(with([](Bytes* b) { b->resize(0x50); }) == files::ROM_DAMAGED);
    CHECK(with([](Bytes* b) { b->pop_back(); }) == files::ROM_DAMAGED);
    // Each number of the header, too large by far and by one byte, and so large that a sum would wrap round.
    for (const size_t at : {0x18, 0x20, 0x38, 0x40, 0x48}) {
        for (const uint64_t value : {~0ull, 1ull << 63, static_cast<unsigned long long>(whole.size()) + 1, ~0ull - 0x4f}) {
            CHECK(with([&](Bytes* b) { SetNumber(b, at, value, 8); }) == files::ROM_DAMAGED);
        }
    }
    CHECK(with([](Bytes* b) { SetNumber(b, 0x20, 0, 8); }) == files::ROM_DAMAGED);  // no folder at all
    // The root's first folder: itself, outside, not at a multiple of four; the root's first file likewise.
    for (const uint32_t value : {0u, 0xfffffff0u, 2u, 0x1000000u}) {
        CHECK(with([&](Bytes* b) { SetNumber(b, folders + 8, value, 4); }) == files::ROM_DAMAGED);
    }
    for (const uint32_t value : {0xfffffff0u, 2u, 0x1000000u}) {
        CHECK(with([&](Bytes* b) { SetNumber(b, folders + 0xc, value, 4); }) == files::ROM_DAMAGED);
    }
    // The first file: next one is itself; data and size outside; a name too long, empty, with a slash, "..".
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 4, 0, 4); }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 8, ~0ull, 8); SetNumber(b, list + 0x10, 2, 8); }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 0x10, whole.size(), 8); }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 0x10, ~0ull, 8); }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 0x1c, 0xffffffff, 4); }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 0x1c, 0, 4); }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { (*b)[list + 0x21] = '/'; }) == files::ROM_DAMAGED);
    CHECK(with([&](Bytes* b) { SetNumber(b, list + 0x1c, 2, 4); memcpy(&(*b)[list + 0x20], "..", 2); }) == files::ROM_DAMAGED);
    // Anything may stand in the tables: it must come to an answer, and what it then lists must be readable.
    uint32_t random = 1;
    int fine = 0;
    for (int i = 0; i < 4000; i++) {
        const files::RomProblem problem = with([&](Bytes* b) {
            for (int n = 0; n < 1 + i % 3; n++) {
                random = random * 1664525 + 1013904223;
                const size_t at = (random >> 8) % 3 == 0 ? (random >> 10) % 0x50 : folders + (random >> 10) % (b->size() - folders);
                (*b)[at] = static_cast<uint8_t>(random >> 24);
            }
        });
        if (problem == files::ROM_FINE) {
            fine++;
            const auto opened = files::RomFiles::Open({image.u8string(), ""});
            std::vector<files::RomEntry> entries;
            CHECK(opened != nullptr && opened->List("", &entries));
            for (const files::RomEntry& entry : entries) {
                Bytes bytes;
                CHECK(opened == nullptr || entry.isFolder || opened->Read(entry.name, &bytes));
            }
        }
    }
    printf("  of 4000 images with random damage %d could still be read\n", fine);
    // Cut while the game has it open: an error, and no wrong bytes.
    Store(image, whole);
    const auto opened = files::RomFiles::Open({image.u8string(), ""});
    const auto file = opened->OpenFile("z.txt");
    std::error_code error;
    stdfs::resize_file(image, 0x200, error);
    char buffer[4];
    CHECK(!error && file != nullptr && file->ReadAt(0, buffer, 4) == -1);
    CHECK(opened->OpenFile("z.txt") == nullptr);
    stdfs::remove(image, error);
}

static void TestUpdate(const stdfs::path& root, const stdfs::path& images) {
    Put(root / "game" / "a" / "one.txt", "one");
    Put(root / "game" / "a" / "deep" / "two.txt", "two two");
    Put(root / "game" / "z.txt", "last");
    Put(root / "update" / "A" / "One.txt", "newer one");  // (other capitals)
    Put(root / "update" / "a" / "new.txt", "new");
    Put(root / "update" / "only" / "here.txt", "here");
    const std::string update = (root / "update").u8string();
    for (const stdfs::path& game : {root / "game", images / "small.bin"}) {
        for (const std::string& over : {update, (images / "update.bin").u8string()}) {
            files::SetRomDirectory(game.u8string(), over);
            CHECK(fs::MountRom("contents", nullptr, 0).IsSuccess());
            CHECK(Get("contents:/a/one.txt") == "newer one");
            CHECK(Get("contents:/a/new.txt") == "new");
            CHECK(Get("contents:/a/deep/two.txt") == "two two");
            CHECK(Get("contents:/only/here.txt") == "here");
            CHECK(Get("contents:/z.txt") == "last");
            CHECK(ListNames("contents:/a").find("new.txt:3") != std::string::npos && ListNames("contents:/a").find("deep/") != std::string::npos);
            CHECK(ListNames("contents:/a").find(":3 ") != 0 && ListNames("contents:/a").find("ne.txt:9") != std::string::npos);
            CHECK(ListNames("contents:/a").find("one.txt:3") == std::string::npos);
            CHECK(files::HasRomFolder("only") && files::HasRomFolder("a/deep") && files::HasRomFile("z.txt") && !files::HasRomFile("only/none"));
            fs::Unmount("contents");
        }
        // An update that has gone: the game alone.
        files::SetRomDirectory(game.u8string(), (root / "gone").u8string());
        CHECK(fs::MountRom("contents", nullptr, 0).IsSuccess() && Get("contents:/a/one.txt") == "one");
        fs::Unmount("contents");
    }
    files::SetRomDirectory((root / "gone").u8string(), update);
    CHECK(fs::MountRom("contents", nullptr, 0).IsFailure() && !files::HasRomFile("a/new.txt"));
}

static void PutText(const stdfs::path& game, size_t size) { Put(game / "msg/US_English_Final/muj.msbt", std::string(size, 'x')); }

static files::RomVersion Version(const stdfs::path& game, const stdfs::path& update = {}) {
    const auto opened = files::RomFiles::Open({game.u8string(), update.u8string()});
    return opened != nullptr ? files::GetRomVersion(*opened) : files::ROM_OTHER_GAME;
}

static void TestVersions(const stdfs::path& root) {
    const auto make = [&](const char* name, size_t size, std::initializer_list<const char*> folders) {
        PutText(root / name, size);
        for (const char* folder : folders) {
            stdfs::create_directories(root / name / folder);
        }
        return root / name;
    };
    const stdfs::path old = make("100", 128480, {"sound", "ui", "character", "map", "shaders", "effect"});
    const stdfs::path update = make("update-only", 128496, {"script"});
    CHECK(Version(old) == files::ROM_100);
    CHECK(Version(update) == files::ROM_UPDATE_ONLY);
    CHECK(Version(old, update) == files::ROM_101);
    CHECK(Version(make("101", 128496, {"sound", "ui", "character", "map", "shaders", "effect"})) == files::ROM_101);
    CHECK(Version(make("half", 128496, {"sound", "ui", "character", "map"})) == files::ROM_INCOMPLETE);
    CHECK(Version(make("other", 5, {"sound", "ui", "character", "map"})) == files::ROM_UNKNOWN_VERSION);
    stdfs::remove_all(root / "other/msg");
    CHECK(Version(root / "other") == files::ROM_INCOMPLETE);
    CHECK(Version(make("nothing", 5, {})) == files::ROM_OTHER_GAME);
}

/** Every file of the image against the folder it was made from. */
static void Compare(const stdfs::path& folder, const stdfs::path& image) {
    const auto start = std::chrono::steady_clock::now();
    const auto opened = files::RomFiles::Open({image.u8string(), ""});
    const auto time = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
    CHECK(opened != nullptr);
    int count = 0;
    uint64_t size = 0;
    const std::function<void(const std::string&)> look = [&](const std::string& path) {
        std::vector<files::RomEntry> entries;
        CHECK(opened->List(path, &entries));
        for (const files::RomEntry& entry : entries) {
            const std::string own = path.empty() ? entry.name : path + "/" + entry.name;
            if (entry.isFolder) {
                look(own);
                continue;
            }
            Bytes bytes;
            CHECK(opened->Read(own, &bytes) && bytes == Load(folder / stdfs::u8path(own)));
            count++;
            size += bytes.size();
        }
    };
    if (opened != nullptr) {
        look("");
    }
    printf("  %d files with %llu bytes compared; the image was opened in %lld us\n", count, static_cast<unsigned long long>(size), static_cast<long long>(time.count()));
}

int main(int argc, char** argv) {
    if (argc == 3) {
        Compare(stdfs::u8path(argv[1]), stdfs::u8path(argv[2]));
        return Report("test_rom, a real copy");
    }
    if (argc != 2) {
        printf("test_rom: give the folder with the images (run.sh does)\n");
        return 1;
    }
    const stdfs::path images = stdfs::u8path(argv[1]);
    const stdfs::path root = images / "files";
    TestImage(images);
    TestFar(images);
    TestDamaged(images);
    TestUpdate(root, images);
    TestVersions(root);
    return Report("test_rom");
}
