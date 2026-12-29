// New rooms of the mods: "maps" in a mod.json names them, and the room of the game whose model each has:
//
//   "maps": {"gor_99": {"files": "gor_01"}}
//
// The game knows its rooms from one table, which gets a row more for each. A new room begins empty: no people, no things and no
// ways out but those of the mod's maps/gor_99.json and scripts/gor_99.as.
#include "new_rooms.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <list>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "fs/elf_file.h"
#include "mods.h"
#include "pcc/json.h"
#include "wld/fld/gmap/gmap.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;
using pcc::json::Json;
using wld::fld::gmap::MapData;

constexpr const char* TABLE = "wld::fld::data::s_data";
constexpr size_t MOST_ROOMS = 64;  // of all mods together
constexpr uintmax_t LARGEST_MANIFEST = 1024 * 1024;

std::mutex s_Mutex;
std::atomic<const fs::Elf*> s_File{nullptr};
std::atomic<MapData*> s_Table{nullptr};  // null: the game's own
const MapData* s_GamesTable = nullptr;
// A row is pointed to for as long as Mario is in its room, so none is ever taken away.
std::list<std::vector<MapData>> s_Tables;
std::list<std::string> s_Names;
std::vector<MapData> s_OwnRooms;  // those of AddRoom

/** Like the game's: three letters, '_' and two digits. */
bool IsRoomName(const std::string& name) {
    const auto isLetter = [&name](size_t at) { return name[at] >= 'a' && name[at] <= 'z'; };
    const auto isDigit = [&name](size_t at) { return name[at] >= '0' && name[at] <= '9'; };
    return name.size() == 6 && isLetter(0) && isLetter(1) && isLetter(2) && name[3] == '_' && isDigit(4) && isDigit(5);
}

const MapData* FindRow(const std::vector<MapData>& rows, const std::string& name) {
    for (const MapData& row : rows) {
        if (row.m_Name != nullptr && name == row.m_Name) {
            return &row;
        }
    }
    return nullptr;
}

std::map<std::string, std::string> s_Models;  // the rooms of mods, and the game's room that each looks like (s_Mutex)

void AddRooms(const Mod& mod, std::vector<MapData>* rows, size_t* count) {
    std::error_code error;
    const stdfs::path file = mod.folder / "mod.json";
    const uintmax_t size = stdfs::file_size(file, error);
    if (error || size > LARGEST_MANIFEST) {
        return;
    }
    std::ifstream in(file, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Json json;
    std::string reason;
    if (!pcc::json::Parse(text, &json, &reason) || json.type != Json::Object) {
        return;  // (the list of mods says so)
    }
    const Json* const maps = json.Get("maps");
    if (maps == nullptr || maps->type != Json::Object) {
        return;
    }
    for (const auto& [name, value] : maps->fields) {
        const Json* const files = value.type == Json::Object ? value.Get("files") : nullptr;
        const MapData* const model = files != nullptr && files->type == Json::String ? FindRow(*rows, files->s) : nullptr;
        if (!IsRoomName(name) || model == nullptr || FindRow(*rows, name) != nullptr || *count >= MOST_ROOMS) {
            fprintf(stderr, "[mods] %s: the room \"%s\" of mod.json can't be made\n", mod.name.c_str(), name.c_str());
            continue;
        }
        s_Names.push_back(name);
        MapData row = *model;
        if (row.m_RenderParamsId == nullptr) {
            row.m_RenderParamsId = model->m_MapId;  // (the light of the room it looks like)
        }
        row.m_Name = row.m_MapId = s_Names.back().c_str();
        row.m_ScriptName = row.m_Name;  // (there is none, so the game takes its empty one)
        row.m_ObjVariant = row.m_Variant = row.m_ItemVariant = nullptr;
        rows->push_back(row);
        ++*count;
        s_Models[name] = files->s;
        fprintf(stderr, "[mods] %s: the new room %s, which looks like %s\n", mod.name.c_str(), name.c_str(), files->s.c_str());
    }
}

/** With s_Mutex held. The table changes in one step, since other threads look into it. */
void MakeTable() {
    s_Models.clear();
    std::vector<MapData> rows;
    size_t count = 0;
    for (const MapData* row = s_GamesTable; row != nullptr && row->m_Name != nullptr; row++) {
        rows.push_back(*row);
    }
    if (rows.empty()) {
        return;
    }
    rows.insert(rows.end(), s_OwnRooms.begin(), s_OwnRooms.end());
    for (const Mod& mod : GetMods()) {
        if (mod.isOn) {
            AddRooms(mod, &rows, &count);
        }
    }
    if (count == 0 && s_OwnRooms.empty()) {
        s_Table = nullptr;
        return;
    }
    rows.push_back(MapData());
    s_Tables.push_back(std::move(rows));
    s_Table = s_Tables.back().data();
}

void ReadAgain() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    MakeTable();
}

[[maybe_unused]] const bool s_IsHeard = (OnRefresh(ReadAgain), true);

}  // namespace

std::vector<std::string> GetRoomNames() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::vector<std::string> names;
    const MapData* row = s_Table != nullptr ? s_Table.load() : s_GamesTable;
    for (; row != nullptr && row->m_Name != nullptr; row++) {
        names.push_back(row->m_Name);
    }
    return names;
}

std::string GetModelRoom(const std::string& name) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto found = s_Models.find(name);
    return found != s_Models.end() ? found->second : name;
}

bool AddRoom(const MapData& row) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (s_File == nullptr) {
        return false;
    }
    if (FindRow(s_OwnRooms, row.m_Name) == nullptr) {
        s_OwnRooms.push_back(row);
        MakeTable();
    }
    return true;
}

void AddNewRooms(const fs::Elf* elf, const char* path) {
    if (path != nullptr && strstr(path, "map/MapId.elf") != nullptr) {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Table = nullptr;
        s_GamesTable = static_cast<const MapData*>(elf->getSymbol(TABLE));
        s_File = elf;
        MakeTable();
    }
}

void ForgetNewRooms(const fs::Elf* elf) {
    if (s_File == elf) {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Table = nullptr;
        s_GamesTable = nullptr;
        s_File = nullptr;
    }
}

}  // namespace mods
}  // namespace pce

void* pce_FindMadeTable(const fs::Elf* elf, const char* name) {
    using namespace pce::mods;
    MapData* const table = s_Table;
    return table != nullptr && s_File == elf && strcmp(name, TABLE) == 0 ? table : nullptr;
}
