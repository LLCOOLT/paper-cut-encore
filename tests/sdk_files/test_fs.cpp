#include <string.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "nn/fs/fs_Mount.h"
#include "nn/fs/fs_SaveData.h"
#include "pce/files.h"

namespace fs = nn::fs;
namespace stdfs = std::filesystem;

static void Put(const stdfs::path& path, const std::string& data) {
    stdfs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << data;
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

static void Write(const char* path, const std::string& data) {
    fs::FileHandle file;
    CHECK(fs::OpenFile(&file, path, fs::OpenMode_Write | fs::OpenMode_AllowAppend).IsSuccess());
    CHECK(fs::WriteFile(file, 0, data.data(), data.size(), fs::WriteOption::MakeValue(1)).IsSuccess());
    CHECK(fs::SetFileSize(file, static_cast<int64_t>(data.size())).IsSuccess());
    fs::CloseFile(file);
}

static void TestRom(const stdfs::path& root) {
    Put(root / "rom" / "font" / "Main.bin", "hello rom");
    Put(root / "rom" / "script" / "a.as", "a");
    Put(root / "rom" / "script" / "b.as.zst", "bb");
    stdfs::create_directories(root / "rom" / "script" / "sub");
    Put(root / "secret.txt", "secret");
    Put(root / "mod" / "new.bin", "modded");

    CHECK(fs::MountRom("contents", nullptr, 0).IsFailure());
    pce::files::SetRomDirectory((root / "rom").u8string());
    size_t cache = 0;
    CHECK(fs::QueryMountRomCacheSize(&cache).IsSuccess() && cache != 0);
    CHECK(fs::MountRom("contents", nullptr, cache).IsSuccess());

    CHECK(Get("contents:/font/Main.bin") == "hello rom");
    CHECK(Get("contents://font//Main.bin") == "hello rom");
    CHECK(Get("contents:/FONT/main.BIN") == "hello rom");  // the fall back
    fs::DirectoryEntryType type;
    CHECK(fs::GetEntryType(&type, "contents:/font/Main.bin").IsSuccess() && type == fs::DirectoryEntryType_File);
    CHECK(fs::GetEntryType(&type, "contents:/font").IsSuccess() && type != fs::DirectoryEntryType_File);
    CHECK(fs::IsResultPathNotFound(fs::GetEntryType(&type, "contents:/font/Main.bin.zst")));
    CHECK(fs::IsResultPathNotFound(fs::GetEntryType(&type, "contents:/font/Main.bin/x")));
    CHECK(fs::IsResultPathNotFound(fs::GetEntryType(&type, "nowhere:/a")));

    fs::FileHandle file;
    CHECK(fs::IsResultPathNotFound(fs::OpenFile(&file, "contents:/none", fs::OpenMode_Read)));
    CHECK(file.handle == nullptr);
    fs::CloseFile(file);
    for (const char* bad : {"contents:/../secret.txt", "contents:/font/../../secret.txt", "contents:/c:/x",
                            "contents:/font\\Main.bin", "contents:font/Main.bin", "contents:/./font/Main.bin",
                            "contents:/.. /secret.txt", "contents:/NUL"}) {
        CHECK(fs::OpenFile(&file, bad, fs::OpenMode_Read).IsFailure());
    }
    CHECK(fs::OpenFile(&file, "contents:/font/Main.bin", fs::OpenMode_Write).IsFailure());
    CHECK(fs::CreateFile("contents:/x", 1).IsFailure());
    CHECK(fs::DeleteFile("contents:/font/Main.bin").IsFailure());
    CHECK(fs::CreateDirectory("contents:/newdir").IsFailure());

    CHECK(fs::OpenFile(&file, "contents:/font/Main.bin", fs::OpenMode_Read).IsSuccess());
    char buffer[64];
    size_t got = 0;
    CHECK(fs::ReadFile(&got, file, 6, buffer, sizeof(buffer)).IsSuccess() && got == 3);
    CHECK(fs::ReadFile(file, 6, buffer, sizeof(buffer)).IsFailure());
    CHECK(fs::ReadFile(&got, file, 100, buffer, 1).IsFailure() && got == 0);
    std::vector<std::thread> threads;
    int wrong[4] = {};
    for (int t = 0; t < 4; t++) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 2000; i++) {
                char one = 0;
                const int at = (i * 7 + t) % 9;
                if (fs::ReadFile(file, at, &one, 1).IsFailure() || one != "hello rom"[at]) {
                    wrong[t]++;
                }
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    CHECK(wrong[0] + wrong[1] + wrong[2] + wrong[3] == 0);
    fs::CloseFile(file);

    fs::DirectoryHandle directory;
    CHECK(fs::OpenDirectory(&directory, "contents:/script/", fs::OpenDirectoryMode_File).IsSuccess());
    int64_t count = 0;
    CHECK(fs::GetDirectoryEntryCount(&count, directory).IsSuccess() && count == 2);
    static fs::DirectoryEntry entries[4];
    int64_t read = 0;
    CHECK(fs::ReadDirectory(&read, entries, directory, 1).IsSuccess() && read == 1);
    CHECK(strcmp(entries[0].name, "a.as") == 0 && entries[0].type == fs::DirectoryEntryType_File);
    CHECK(fs::ReadDirectory(&read, entries, directory, 4).IsSuccess() && read == 1);
    CHECK(strcmp(entries[0].name, "b.as.zst") == 0 && entries[0].fileSize == 2);
    CHECK(fs::ReadDirectory(&read, entries, directory, 4).IsSuccess() && read == 0);
    fs::CloseDirectory(directory);
    CHECK(fs::OpenDirectory(&directory, "contents:/none", fs::OpenDirectoryMode_File).IsFailure());
    CHECK(directory.handle == nullptr);
    read = 5;
    fs::ReadDirectory(&read, entries, directory, 4);
    CHECK(read == 0);
    fs::CloseDirectory(directory);

    const std::string mod = (root / "mod" / "new.bin").u8string();
    pce::files::SetRomRedirect([mod](const std::string& path, std::string* host) {
        *host = mod;
        return path == "font/Main.bin" || path == "added.bin";
    });
    CHECK(Get("contents:/font/Main.bin") == "modded");
    CHECK(Get("contents:/added.bin") == "modded");
    CHECK(Get("contents:/script/a.as") == "a");
    pce::files::SetRomRedirect(nullptr);
    CHECK(Get("contents:/font/Main.bin") == "hello rom");
    fs::Unmount("contents");
    CHECK(Get("contents:/font/Main.bin") == "<none>");
}

static void TestSave(const stdfs::path& root) {
    const nn::account::Uid user = {};
    const stdfs::path save = root / "save";
    pce::files::SetSaveDirectory(save.u8string());

    CHECK(fs::MountSaveData("save", user).IsSuccess());
    CHECK(fs::MountSaveData("save", user).IsFailure());
    CHECK(fs::CreateDirectory("save:/dir").IsSuccess());
    CHECK(fs::IsResultPathAlreadyExists(fs::CreateDirectory("save:/dir")));
    fs::DirectoryEntryType type;
    CHECK(fs::IsResultPathNotFound(fs::GetEntryType(&type, "save:/dir/a.bin")));
    CHECK(fs::IsResultPathNotFound(fs::CreateFile("save:/no/a.bin", 0)));
    CHECK(fs::CreateFile("save:/dir/a.bin", 0).IsSuccess());
    CHECK(fs::IsResultPathAlreadyExists(fs::CreateFile("save:/dir/a.bin", 0)));
    Write("save:/dir/a.bin", "first");

    fs::FileHandle file;
    fs::FileHandle other;
    CHECK(fs::OpenFile(&file, "save:/dir/a.bin", fs::OpenMode_Write).IsSuccess());
    CHECK(fs::OpenFile(&other, "save:/dir/a.bin", fs::OpenMode_Read).IsFailure());
    CHECK(fs::DeleteFile("save:/dir/a.bin").IsFailure());
    CHECK(fs::Commit("save").IsFailure());
    CHECK(fs::WriteFile(file, 3, "xyz", 3, fs::WriteOption::MakeValue(0)).IsFailure());  // would append
    CHECK(fs::WriteFile(file, 1, "IR", 2, fs::WriteOption::MakeValue(0)).IsSuccess());
    fs::CloseFile(file);
    CHECK(Get("save:/dir/a.bin") == "fIRst");
    CHECK(!stdfs::exists(save / "data" / "dir" / "a.bin"));  // not committed yet
    CHECK(fs::Commit("save").IsSuccess());
    CHECK(stdfs::exists(save / "data" / "dir" / "a.bin"));
    CHECK(!stdfs::exists(save / "commit") && !stdfs::exists(save / "commit.tmp"));
    int64_t free = 0;
    CHECK(fs::GetFreeSpaceSize(&free, "save").IsSuccess() && free > 0);

    Write("save:/dir/a.bin", "lost");
    fs::Unmount("save");
    CHECK(fs::MountSaveData("save", user).IsSuccess());
    CHECK(Get("save:/dir/a.bin") == "fIRst");
    CHECK(fs::DeleteFile("save:/dir/a.bin").IsSuccess());
    fs::Unmount("save");  // not committed, so the file is still there
    CHECK(fs::MountSaveData("save", user).IsSuccess());
    CHECK(Get("save:/dir/a.bin") == "fIRst");
    fs::Unmount("save");

    // A crash while the finished copy was being swapped in: the mount completes it.
    Put(save / "commit" / "b.bin", "from the commit");
    stdfs::remove_all(save / "data");
    CHECK(fs::MountSaveData("save", user).IsSuccess());
    CHECK(Get("save:/b.bin") == "from the commit");
    fs::Unmount("save");
    // A crash while the copy was still being made: the old save stays.
    Put(save / "commit.tmp" / "b.bin", "half");
    CHECK(fs::MountSaveData("save", user).IsSuccess());
    CHECK(Get("save:/b.bin") == "from the commit");
    CHECK(!stdfs::exists(save / "commit.tmp"));
    // A file left open over an unmount, as after a failed write, does not stop the next mount.
    fs::FileHandle left;
    CHECK(fs::OpenFile(&left, "save:/b.bin", fs::OpenMode_Write).IsSuccess());
    CHECK(fs::WriteFile(left, 0, "F", 1, fs::WriteOption::MakeValue(0)).IsSuccess());
    fs::Unmount("save");
    CHECK(fs::MountSaveData("save", user).IsSuccess());
    CHECK(Get("save:/b.bin") == "from the commit");
    fs::CloseFile(left);
    fs::Unmount("save");
}

static void TestRamDisk() {
    const size_t size = fs::GetRamDiskBufferSize(0x8000);
    CHECK(size == 0x8000);
    std::vector<uint8_t> buffer(size, 0xcc);
    CHECK(fs::MountRamDisk("cache", buffer.data(), size).IsSuccess());
    int64_t free = 0;
    CHECK(fs::GetFreeSpaceSize(&free, "cache").IsSuccess() && free == 0x8000);
    CHECK(fs::CreateFile("cache:/a", 0x2001).IsSuccess());
    CHECK(fs::GetFreeSpaceSize(&free, "cache").IsSuccess() && free == 0x5000);
    CHECK(fs::CreateFile("cache:/big", 0x6000).IsFailure());
    CHECK(fs::CreateFile("cache:/b", 0x5000).IsSuccess());

    fs::FileHandle file;
    CHECK(fs::OpenFile(&file, "cache:/a", fs::OpenMode_Read | fs::OpenMode_Write).IsSuccess());
    std::vector<uint8_t> data(0x2001);
    CHECK(fs::ReadFile(file, 0, data.data(), data.size()).IsSuccess() && data[0] == 0 && data[0x2000] == 0);
    for (size_t i = 0; i < data.size(); i++) {
        data[i] = static_cast<uint8_t>(i * 31);
    }
    CHECK(fs::WriteFile(file, 0, data.data(), data.size(), fs::WriteOption::MakeValue(1)).IsSuccess());
    std::vector<uint8_t> back(data.size());
    CHECK(fs::ReadFile(file, 0, back.data(), back.size()).IsSuccess() && back == data);
    fs::CloseFile(file);
    CHECK(fs::DeleteFile("cache:/b").IsSuccess());
    CHECK(fs::GetFreeSpaceSize(&free, "cache").IsSuccess() && free == 0x5000);

    CHECK(fs::OpenFile(&file, "cache:/a", fs::OpenMode_Read).IsSuccess());
    fs::Unmount("cache");
    CHECK(fs::ReadFile(file, 0, back.data(), 1).IsFailure());  // the buffer is the game's again
    fs::CloseFile(file);
}

int main() {
    const stdfs::path root =
        stdfs::temp_directory_path() /
        ("pce-sdk-fs-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    stdfs::create_directories(root);
    TestRom(root);
    TestSave(root);
    TestRamDisk();
    std::error_code ignored;
    stdfs::remove_all(root, ignored);
    return Report("test_fs");
}
