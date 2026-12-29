#include "finds/rooms.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <set>
#include <thread>
#include <vector>

#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "pouch/switch.h"
#include "zstd/zstd.h"

namespace pce {
namespace finds {

namespace {

const char* const FLAGS[] = {"GSWF_STARPIECE_", "GSWF_SHINE_"};
const char* const FILES[] = {"data_Aobj", "data_Item", "data_Mobj"};
const char MAPS[] = "contents:/data/map/";
const int OPEN_DIRECTORIES = 1;

/** A room's flags of each kind. */
struct Room {
    std::set<std::string> flags[2];
};
/** What the thread has read; it writes all of it before it says so, and nobody changes it after that. */
struct Rooms {
    std::map<std::string, Room> all;
    std::map<std::string, std::set<std::string>> items;  // the rooms that have an item, by its id
    std::atomic<bool> isRead = false;
};
Rooms& GetRooms() {
    static Rooms* const s_Rooms = new Rooms;  // (never freed: the thread may still be at work when the program ends)
    return *s_Rooms;
}

std::vector<char> ReadPacked(const std::string& path) {
    std::vector<char> bytes;
    nn::fs::FileHandle file;
    if (nn::fs::OpenFile(&file, path.c_str(), nn::fs::OpenMode_Read).IsFailure()) {
        return bytes;
    }
    s64 size = 0;
    std::vector<char> packed;
    if (nn::fs::GetFileSize(&size, file).IsSuccess() && size > 0) {
        packed.resize(size);
        if (nn::fs::ReadFile(file, 0, packed.data(), packed.size()).IsFailure()) {
            packed.clear();
        }
    }
    nn::fs::CloseFile(file);
    const unsigned long long whole = packed.empty() ? 0 : ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (whole > 0 && whole < 64 * 1024 * 1024) {  // (also the numbers that stand for an error are larger)
        bytes.resize(whole);
        if (ZSTD_decompress(bytes.data(), whole, packed.data(), packed.size()) != whole) {
            bytes.clear();
        }
    }
    return bytes;
}

void Search(const std::vector<char>& bytes, Room* room) {
    for (int kind = 0; kind < 2; kind++) {
        const size_t length = strlen(FLAGS[kind]);
        for (auto at = bytes.begin();; ++at) {
            at = std::search(at, bytes.end(), FLAGS[kind], FLAGS[kind] + length);
            if (bytes.end() - at < static_cast<ptrdiff_t>(length + 3)) {
                break;
            }
            if (at[length + 2] == '\0') {  // two digits and the end of the text
                room->flags[kind].insert(std::string(&*at, length + 2));
            }
        }
    }
}

/** The items' ids among the texts: each begins after the end of another text. */
void SearchItems(const std::vector<char>& bytes, const std::string& room, std::map<std::string, std::set<std::string>>* items) {
    const char START[] = "\0ITEM_";
    const size_t length = sizeof(START) - 1;
    for (auto at = bytes.begin();; ++at) {
        at = std::search(at, bytes.end(), START, START + length);
        const auto end = at != bytes.end() ? std::find(at + 1, bytes.end(), '\0') : at;
        if (end == bytes.end()) {
            break;
        }
        (*items)[std::string(at + 1, end)].insert(room);
    }
}

void Read() {
    Rooms& rooms = GetRooms();
    nn::fs::DirectoryHandle folder;
    std::vector<std::string> names;
    if (nn::fs::OpenDirectory(&folder, MAPS, nn::fs::OpenDirectoryMode_File | OPEN_DIRECTORIES).IsSuccess()) {
        std::vector<nn::fs::DirectoryEntry> entry(1);
        for (int64_t count = 0; nn::fs::ReadDirectory(&count, entry.data(), folder, 1).IsSuccess() && count > 0;) {
            names.push_back(entry[0].name);
        }
        nn::fs::CloseDirectory(folder);
    }
    int numbers[2] = {};
    for (const std::string& name : names) {
        Room room;
        for (const char* file : FILES) {
            const std::vector<char> bytes = ReadPacked(MAPS + name + "/" + file + ".elf.zst");
            Search(bytes, &room);
            SearchItems(bytes, name, &rooms.items);
        }
        if (!room.flags[0].empty() || !room.flags[1].empty()) {
            numbers[0] += static_cast<int>(room.flags[0].size());
            numbers[1] += static_cast<int>(room.flags[1].size());
            rooms.all.emplace(name, std::move(room));
        }
    }
    fprintf(stderr, "[finds] %d Star Pieces and %d Shine Sprites in %d rooms\n", numbers[0], numbers[1], static_cast<int>(rooms.all.size()));
    rooms.isRead.store(true, std::memory_order_release);
}

}  // namespace

/** Reads them when it is first asked. */
static bool AreRead() {
    static bool s_IsAsked = false;
    if (!s_IsAsked) {
        s_IsAsked = true;
        std::thread(Read).detach();
    }
    return GetRooms().isRead.load(std::memory_order_acquire);
}

std::string FindItem(const std::string& item) {
    if (!AreRead()) {
        return "";
    }
    const auto& items = GetRooms().items;
    const auto found = items.find(item);
    return found != items.end() && found->second.size() == 1 ? *found->second.begin() : "";
}

bool Count(const std::string& start, Found* pieces, Found* sprites) {
    const Rooms& rooms = GetRooms();
    *pieces = *sprites = {};
    if (!AreRead() || pouch::g_Switch == nullptr) {
        return false;
    }
    std::set<std::string> flags[2];  // (a few stand in two forms of one room)
    for (auto room = rooms.all.lower_bound(start); room != rooms.all.end() && room->first.compare(0, start.size(), start) == 0; ++room) {
        for (int kind = 0; kind < 2; kind++) {
            flags[kind].insert(room->second.flags[kind].begin(), room->second.flags[kind].end());
        }
    }
    for (int kind = 0; kind < 2; kind++) {
        Found* const count = kind == 0 ? pieces : sprites;
        count->all = static_cast<int>(flags[kind].size());
        count->found = static_cast<int>(std::count_if(flags[kind].begin(), flags[kind].end(),
                                                      [](const std::string& flag) { return pouch::g_Switch->getGswf(flag.c_str()); }));
    }
    return true;
}

}  // namespace finds
}  // namespace pce
