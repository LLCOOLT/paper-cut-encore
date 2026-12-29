// The remake's folder, as Paper Cut's own code asks for it (port/include/port/remake_music.h and others). Here the remake
// is the game itself, so its files are always there. They are read where the game reads them, through its file system, and
// a mod's file counts as the game's.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <process.h>
#include <wchar.h>
#endif

#include "hud/hud.h"
#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "port/remake_icons.h"
#include "port/remake_music.h"
#include "port/remake_toggle.h"
#include "port/remake_vivian.h"

namespace {

const char MOUNT[] = "contents:";
const int ENTRY_DIRECTORY = 0;  // DirectoryEntry::type
const int OPEN_DIRECTORIES = 1;

/**
 * The game's name for a path in the remake's folder: under PORT_REMAKE_TREE_ROOT, or beginning with "contents:" as
 * portRemakeFolderFile gives them. "" for any other path.
 */
std::string GetGamePath(const char* path) {
    const size_t rootLength = sizeof(PORT_REMAKE_TREE_ROOT) - 1, mountLength = sizeof(MOUNT) - 1;
    const char* rest = nullptr;
    if (path != nullptr && strncmp(path, PORT_REMAKE_TREE_ROOT, rootLength) == 0 && (path[rootLength] == '\0' || path[rootLength] == '/')) {
        rest = path + rootLength;
    } else if (path != nullptr && strncmp(path, MOUNT, mountLength) == 0) {
        rest = path + mountLength;
    } else {
        return "";
    }
    // One '/' between the parts, none at the end.
    std::string name = MOUNT;
    name += '/';
    for (; *rest != '\0'; rest++) {
        const char c = *rest == '\\' ? '/' : *rest;
        if (c != '/' || name.back() != '/') {
            name += c;
        }
    }
    if (name.size() > mountLength + 1 && name.back() == '/') {
        name.pop_back();
    }
    return name;
}

bool IsFile(const std::string& path) {
    nn::fs::FileHandle file;
    if (path.empty() || !nn::fs::OpenFile(&file, path.c_str(), nn::fs::OpenMode_Read).IsSuccess()) {
        return false;
    }
    nn::fs::CloseFile(file);
    return true;
}

/** The names in a folder of the game, with whether each is a folder. False: there is no such folder. */
bool ReadFolder(const std::string& path, std::vector<std::pair<std::string, bool>>* names) {
    nn::fs::DirectoryHandle folder;
    if (!nn::fs::OpenDirectory(&folder, path.c_str(), nn::fs::OpenDirectoryMode_File | OPEN_DIRECTORIES).IsSuccess()) {
        return false;
    }
    std::vector<nn::fs::DirectoryEntry> entries(64);
    int64_t count = 0;
    while (nn::fs::ReadDirectory(&count, entries.data(), folder, static_cast<int64_t>(entries.size())).IsSuccess() && count > 0) {
        for (int64_t i = 0; i < count; i++) {
            names->push_back({entries[i].name, entries[i].type == ENTRY_DIRECTORY});
        }
    }
    nn::fs::CloseDirectory(folder);
    return true;
}

/** An empty file that nobody else sees and that is gone when it is closed. */
FILE* OpenScratch(size_t size) {
#if defined(_WIN32)
    // (with the process, since the name is only free of what is there already: two games may ask at once)
    wchar_t* const name = _wtempnam(nullptr, (L"pce" + std::to_wstring(_getpid()) + L"_").c_str());
    // (T: kept in memory while there is room, D: deleted as it closes)
    FILE* const file = name != nullptr ? _wfopen(name, L"w+bTD") : nullptr;
    free(name);
    (void)size;
    return file;
#elif defined(__APPLE__)
    (void)size;
    return tmpfile();
#else
    return fmemopen(nullptr, size + 1, "w+b");
#endif
}

/** A file of the game as a FILE, which its own handles aren't: read whole. */
FILE* OpenGameFile(const std::string& path) {
    nn::fs::FileHandle handle;
    if (path.empty() || !nn::fs::OpenFile(&handle, path.c_str(), nn::fs::OpenMode_Read).IsSuccess()) {
        return nullptr;
    }
    int64_t size = 0;
    FILE* file = nn::fs::GetFileSize(&size, handle).IsSuccess() ? OpenScratch(static_cast<size_t>(size)) : nullptr;
    std::vector<char> part(1 << 20);
    for (int64_t at = 0; file != nullptr && at < size;) {
        const size_t length = static_cast<size_t>(size - at < static_cast<int64_t>(part.size()) ? size - at : part.size());
        if (!nn::fs::ReadFile(handle, at, part.data(), length).IsSuccess() || fwrite(part.data(), 1, length, file) != length) {
            fclose(file);
            file = nullptr;
        }
        at += static_cast<int64_t>(length);
    }
    nn::fs::CloseFile(handle);
    if (file != nullptr) {
#if !defined(_WIN32) && !defined(__APPLE__)
        // A file in memory ends where it was written to only once that was put in.
        fflush(file);
#endif
        rewind(file);
    }
    return file;
}

int EachGameFile(const std::string& folder, const std::string& rel, void (*fn)(const char*, void*), void* user) {
    std::vector<std::pair<std::string, bool>> names;
    if (!ReadFolder(folder, &names)) {
        return 0;
    }
    int count = 0;
    for (const auto& [name, isFolder] : names) {
        if (isFolder) {
            count += EachGameFile(folder + (folder.back() == '/' ? "" : "/") + name, rel + name + "/", fn, user);
        } else {
            fn((rel + name).c_str(), user);
            count++;
        }
    }
    return count;
}

int EachPlainFile(const char* root, void (*fn)(const char*, void*), void* user) {
    namespace fs = std::filesystem;
    std::error_code error;
    const fs::path folder = fs::u8path(root);
    int count = 0;
    for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored)) {
            fn(it->path().lexically_relative(folder).generic_u8string().c_str(), user);
            count++;
        }
    }
    return count;
}

void TellDone(void (*done)(void* user, int ok)) {
    if (done != nullptr) {
        done(nullptr, 1);
    }
}

}  // namespace

extern "C" {

const char* portRemakeMusicFolder(void) { return MOUNT; }
const char* portRemakeFolderStored(void) { return MOUNT; }
const char* portRemakeFolderNotFound(void) { return ""; }
int portRemakeFolderShort(void) { return 0; }
int portRemakeFolderGeneration(void) { return 1; }

// There is nothing to pick or to forget: the game can't be played without its own files.
void portRemakeMusicSetFolder(const char*) {}
void portRemakeFolderPutBack(const char*) {}
void portRemakeMusicSetFolderLater(const char*, void (*done)(void* user, int ok)) { TellDone(done); }
void portRemakeMusicLookAgainLater(void (*done)(void* user, int ok)) { TellDone(done); }

int portRemakeFolderFile(const char* rel, char* out, size_t size) {
    if (rel == nullptr || rel[0] == '\0') {
        return 0;
    }
    const std::string path = GetGamePath((std::string(MOUNT) + "/" + rel).c_str());
    if (path.size() + 1 > size || !IsFile(path)) {
        return 0;
    }
    memcpy(out, path.c_str(), path.size() + 1);
    return 1;
}

int portRemakeIsTreePath(const char* path) { return !GetGamePath(path).empty(); }

FILE* portRemakeTreeOpen(const char* path) { return OpenGameFile(GetGamePath(path)); }

FILE* portRemakeOpenRead(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return nullptr;
    }
    if (portRemakeIsTreePath(path)) {
        return portRemakeTreeOpen(path);
    }
#if defined(_WIN32)
    return _wfopen(std::filesystem::u8path(path).c_str(), L"rb");
#else
    return fopen(path, "rb");
#endif
}

int portRemakeTreeStat(const char* path) {
    const std::string name = GetGamePath(path);
    if (name.empty()) {
        return 0;
    }
    if (name != std::string(MOUNT) + "/" && IsFile(name)) {
        return 1;
    }
    nn::fs::DirectoryHandle folder;
    if (!nn::fs::OpenDirectory(&folder, name.c_str(), nn::fs::OpenDirectoryMode_File | OPEN_DIRECTORIES).IsSuccess()) {
        return 0;
    }
    nn::fs::CloseDirectory(folder);
    return 2;
}

char* portRemakeTreeList(const char* dir) {
    std::vector<std::pair<std::string, bool>> names;
    const std::string folder = GetGamePath(dir);
    if (folder.empty() || !ReadFolder(folder, &names)) {
        return nullptr;
    }
    std::string text;
    for (const auto& [name, isFolder] : names) {
        text += name + (isFolder ? "\t1\n" : "\t0\n");
    }
    // Given back with free by who asked.
    char* const list = static_cast<char*>(malloc(text.size() + 1));
    if (list != nullptr) {
        memcpy(list, text.c_str(), text.size() + 1);
    }
    return list;
}

int portRemakeTreeRomfs(char* out, size_t size, size_t* files) {
    if (files != nullptr) {
        *files = 0;  // (not counted: that would take a walk through all of them)
    }
    return snprintf(out, size, "%s", PORT_REMAKE_TREE_ROOT) < static_cast<int>(size);
}

int portRemakeFolderEach(const char* root, void (*fn)(const char* rel, void* user), void* user) {
    if (fn == nullptr) {
        return 0;
    }
    if (root != nullptr && root[0] != '\0' && !portRemakeIsTreePath(root)) {
        return EachPlainFile(root, fn, user);
    }
    return EachGameFile(GetGamePath(root != nullptr && root[0] != '\0' ? root : MOUNT), "", fn, user);
}

// Written as the readers of rooms and texts know it: they open what is under it with portRemakeTreeOpen.
const char* portRemake3dRootDir(void) { return PORT_REMAKE_TREE_ROOT; }

// The remake's rooms, models, menus and lines are all there is here, and they can't be put away.
int portRemake3dRoomActive(void) { return pce::hud::IsInGame(); }
int portRemakeModelsOn(void) { return 1; }
int portRemakeUiChosen(void) { return 1; }
int portRemakeUiWanted(void) { return 1; }
int portRemakeLookHeld(void) { return 0; }



// The parts of the Remake look page that make or choose the remake's pictures for the GameCube game: nothing to show.
void portRemakeUiPanel(int) {}
void portRemakeIconsPanel(int) {}
void portRemakeLookLivePanel(int) {}

}  // extern "C"
