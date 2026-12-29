#include "patches.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>

#include "fs/elf_file.h"
#include "mods.h"
#include "new_rooms.h"
#include "port/data_patch.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const uintmax_t FILE_MAX = 4u << 20;
const size_t LINES_MAX = 100000;  // of all mods
const char LISTS_START[] = "btlparty_";  // the lists of who a battle begins with

struct Line {
    std::string mod, place;  // "file:line"
    const PatchTable* table;
    const PatchField* field;
    std::string row;  // "*" for all
    int index;        // of a field with several; -1: all
    port_patch::Value value;
};

/** A file of the game with tables in it, in memory. */
struct Module {
    std::string path;
    struct Change {
        std::vector<u8> before, now;
    };
    std::map<u8*, Change> changes;
};

/** Never destroyed: threads that load files may ask until the very end. */
struct State {
    std::mutex mutex;
    std::vector<Line> lines;  // the lowest mod's first, so that the upper one's count
    std::map<const fs::Elf*, Module> modules;
    std::map<std::string, std::string> problems;
    std::set<std::string> told;  // the lines that the log has
    std::deque<std::string> texts;  // which the game points at from then on
    bool isRead = false;
};
State& GetState() {
    static State* const s_State = new State;
    return *s_State;
}

bool Same(const std::string& a, const char* b) { return b != nullptr && a == b; }

/** Reads "table[row].field[index]"; false, with why. */
bool ReadTarget(const std::string& target, Line* line, std::string* why) {
    std::vector<std::pair<std::string, std::string>> parts;
    if (!port_patch::parseTarget(target, parts) || parts.size() != 2 || parts[0].second.empty()) {
        *why = "\"" + target + "\" isn't table[row].field";
        return false;
    }
    line->table = nullptr;
    line->field = nullptr;
    for (const PatchTable& table : GetPatchTables()) {
        if (parts[0].first == table.name || Same(parts[0].first, table.other)) {
            line->table = &table;
        }
    }
    if (line->table == nullptr) {
        *why = "no table is called " + parts[0].first;
        return false;
    }
    for (const PatchField& field : line->table->fields) {
        if (parts[1].first == field.name || Same(parts[1].first, field.other)) {
            line->field = &field;
        }
    }
    if (line->field == nullptr) {
        *why = parts[0].first + " have nothing called " + parts[1].first;
        return false;
    }
    line->row = parts[0].second;
    // Each part of a row's name may be one of the GameCube version's.
    const size_t slash = line->row.find('/');
    std::string first = line->row.substr(0, slash), second = slash != std::string::npos ? line->row.substr(slash + 1) : "";
    for (std::string* name : {&first, &second}) {
        const std::string own = FromGameCubeName(*name);
        *name = own.empty() ? *name : own;
    }
    line->row = slash != std::string::npos ? first + "/" + second : first;
    std::vector<int> indexes;
    if (!port_patch::resolveIndex(parts[1].second, line->field->count, indexes, *why, nullptr)) {
        *why = parts[1].first + " " + *why;
        return false;
    }
    line->index = indexes.size() > 1 ? -1 : indexes[0];
    return true;
}

/** Whether the value can stand in the field, before any table is there. */
bool CheckValue(const Line& line, std::string* why) {
    u8 bytes[8];
    switch (line.field->kind) {
    case PATCH_WHOLE: return port_patch::encodeInt(line.value, false, line.field->size, bytes, *why);
    case PATCH_SIGNED: return port_patch::encodeInt(line.value, true, line.field->size, bytes, *why);
    case PATCH_REAL: return port_patch::encodeReal(line.value, line.field->size, bytes, *why);
    case PATCH_TEXT: break;
    }
    if (line.value.type != port_patch::Value::Text) {
        *why = "needs \"text\"";
        return false;
    }
    return true;
}

bool ReadValue(const std::string& text, port_patch::Value* value, std::string* why) {
    if (!port_patch::parseValue(text, *value, *why, nullptr)) {
        return false;
    }
    if (value->type == port_patch::Value::Text) {
        const std::string own = FromGameCubeName(value->s);
        value->s = own.empty() ? value->s : own;
    }
    return true;
}

/** Calls `visit` with each file of patches of the mod, its short name and its text. */
void VisitFiles(const Mod& mod, const std::function<void(const std::string&, const std::string&)>& visit) {
    std::vector<stdfs::path> files;
    std::error_code error;
    for (stdfs::directory_iterator it(mod.folder / "patches", error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored) && it->path().extension() == ".txt" && it->file_size(ignored) <= FILE_MAX) {
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const stdfs::path& file : files) {
        std::ifstream stream(file, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        text.erase(0, text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0);  // the mark some editors put before UTF-8
        visit(file.filename().u8string(), text);
    }
}

void Complain(State& state, const std::string& mod, const std::string& place, const std::string& why) {
    state.problems.emplace(mod, "patches/" + place + ": " + why);  // (the page shows the first)
    if (state.told.insert(mod + "/" + place).second) {
        fprintf(stderr, "[mods] %s: patches/%s: %s\n", mod.c_str(), place.c_str(), why.c_str());
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The tables in memory
// ---------------------------------------------------------------------------------------------------------------------

struct Row {
    u8* bytes;
    std::vector<std::string> names;
};

const char* GetText(const u8* at) {
    const char* text;
    memcpy(&text, at, sizeof(text));
    return text;
}

/** Whether a pointer that a table has lies in the file: a list that it leads to is read only then. */
bool IsIn(const fs::Elf& elf, const void* pointer) {
    const uintptr_t at = reinterpret_cast<uintptr_t>(pointer);
    for (const Elf64_Shdr* section : {elf.m_RodataSection, elf.m_DataSection}) {
        if (section != nullptr && at >= elf.m_Base + section->sh_offset && at < elf.m_Base + section->sh_offset + section->sh_size) {
            return true;
        }
    }
    return false;
}

/** "ENEMY_KURIBOO_DEFENCE" as "kuriboo". */
std::string Shorten(std::string name, const char* ending) {
    const std::string START = "ENEMY_";
    const size_t length = strlen(ending);
    name.resize(name.size() > length && name.compare(name.size() - length, length, ending) == 0 ? name.size() - length : name.size());
    name.erase(0, name.compare(0, START.size(), START) == 0 ? START.size() : 0);
    std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return name;
}

/** The rows of a table in which only the first of each list has a name. */
void AddGroups(const PatchTable& table, u8* begin, size_t size, std::vector<Row>* rows) {
    std::string list;
    int number = 0;
    for (u8* at = begin; at + table.size <= begin + size; at += table.size, number++) {
        const char* const name = GetText(at + table.names[0]);
        const char* const second = GetText(at + table.second);
        if (name != nullptr) {
            list = std::string(name) + "/";
            number = 0;
        }
        if (second != nullptr) {
            rows->push_back({at, {list + second, list + std::to_string(number)}});
        }
    }
}

void AddRows(const PatchTable& table, const std::string& list, u8* begin, size_t size, bool endsWithNull, std::vector<Row>* rows) {
    int number = 0;
    for (u8* at = begin; at + table.size <= begin + size; at += table.size, number++) {
        if (GetText(at + table.names[0]) == nullptr) {
            if (endsWithNull) {
                break;
            }
            continue;
        }
        Row row = {at, {}};
        for (const u32 place : table.names) {
            const char* const name = GetText(at + place);
            if (name == nullptr || table.shape == PATCH_SYMBOLS) {
                continue;
            }
            const char* const second = table.second >= 0 ? GetText(at + table.second) : nullptr;
            row.names.push_back(list + name + (second != nullptr ? std::string("/") + second : ""));
            if (table.ending != nullptr) {
                row.names.push_back(Shorten(name, table.ending));
            }
        }
        if (!list.empty()) {
            row.names.push_back(list + std::to_string(number));
        }
        rows->push_back(std::move(row));
    }
}

/** The rows of a table in a file; none when it hasn't got it. */
std::vector<Row> FindRows(const fs::Elf& elf, const std::string& path, const PatchTable& table) {
    std::vector<Row> rows;
    if (path.find(table.file) == std::string::npos || elf.m_StrtabSection == nullptr) {
        return rows;
    }
    const char* const strings = reinterpret_cast<const char*>(elf.m_Base + elf.m_StrtabSection->sh_offset);
    const size_t start = strlen(table.symbol);
    for (s32 i = elf.m_GlobalBegin; i < elf.m_GlobalEnd; i++) {
        const Elf64_Sym& symbol = elf.m_Symbols[i];
        const char* const name = strings + symbol.st_name;
        if (symbol.st_size == 0 || ELF64_ST_BIND(symbol.st_info) != STB_GLOBAL || strncmp(name, table.symbol, start) != 0) {
            continue;
        }
        u8* const begin = reinterpret_cast<u8*>(elf.m_Base + symbol.st_value + elf.m_Sections[symbol.st_shndx].sh_offset);
        if (table.shape == PATCH_ROWS && name[start] == '\0') {
            AddRows(table, "", begin, symbol.st_size, false, &rows);
        } else if (table.shape == PATCH_GROUPS && name[start] == '\0') {
            AddGroups(table, begin, symbol.st_size, &rows);
        } else if (table.shape == PATCH_LISTS && name[start] == '\0') {
            for (size_t at = 0; at + 16 <= symbol.st_size && GetText(begin + at) != nullptr; at += 16) {
                u8* list;
                memcpy(&list, begin + at + 8, sizeof(list));
                if (IsIn(elf, list)) {
                    // (it ends by itself; the bound is only for a damaged file)
                    AddRows(table, std::string(GetText(begin + at)) + "/", list, 64 * table.size, true, &rows);
                }
            }
        } else if (table.shape == PATCH_SYMBOLS) {
            char* end;
            const unsigned long length = strtoul(name + start, &end, 10);
            if (strncmp(end, LISTS_START, strlen(LISTS_START)) == 0 && strlen(end) > length) {
                AddRows(table, std::string(end, length) + "/", begin, symbol.st_size, false, &rows);
            }
        }
    }
    return rows;
}

void Write(Module* module, u8* at, const u8* bytes, size_t size) {
    Module::Change& change = module->changes[at];
    if (change.before.empty()) {
        change.before.assign(at, at + size);
    }
    change.now.assign(bytes, bytes + size);
    memcpy(at, bytes, size);
}

void Apply(State& state, const Line& line, const Row& row, Module* module) {
    const PatchField& field = *line.field;
    for (int i = line.index < 0 ? 0 : line.index; i <= (line.index < 0 ? field.count - 1 : line.index); i++) {
        u8 bytes[8] = {};
        std::string why;  // (asked before: CheckValue)
        if (field.kind == PATCH_TEXT) {
            state.texts.push_back(line.value.s);
            const char* const text = state.texts.back().c_str();
            memcpy(bytes, &text, sizeof(text));
        } else if (field.kind == PATCH_REAL) {
            port_patch::encodeReal(line.value, field.size, bytes, why);
        } else {
            port_patch::encodeInt(line.value, field.kind == PATCH_SIGNED, field.size, bytes, why);
        }
        Write(module, row.bytes + field.offset + static_cast<size_t>(i) * field.size, bytes, field.size);
    }
}

bool Fits(const Line& line, const Row& row) {
    if (line.row == "*") {
        return true;
    }
    const size_t star = line.row.size() >= 2 && line.row.compare(line.row.size() - 2, 2, "/*") == 0 ? line.row.size() - 1 : 0;  // a whole list
    return std::any_of(row.names.begin(), row.names.end(), [&](const std::string& name) {
        return star != 0 ? name.compare(0, star, line.row, 0, star) == 0 : name == line.row;
    });
}

/** Files of one kind share the lines: a unit is in one of five. So a row that isn't there is only a mistake when no file has it. */
bool HasSiblings(const PatchTable& table) { return table.file[strlen(table.file) - 1] == '_' || table.shape == PATCH_SYMBOLS; }

void ApplyAll(State& state, const fs::Elf& elf, Module* module) {
    std::map<const PatchTable*, std::vector<Row>> tables;
    int count = 0;
    for (const Line& line : state.lines) {
        const auto found = tables.find(line.table);
        const std::vector<Row>& rows = found != tables.end() ? found->second : tables.emplace(line.table, FindRows(elf, module->path, *line.table)).first->second;
        bool isUsed = false;
        for (const Row& row : rows) {
            if (Fits(line, row)) {
                Apply(state, line, row, module);
                isUsed = true;
                count++;
            }
        }
        if (!isUsed && !rows.empty() && !HasSiblings(*line.table)) {
            Complain(state, line.mod, line.place, std::string(line.table->name) + " have no " + line.row);
        }
    }
    if (count > 0) {
        fprintf(stderr, "[mods] %s: %d places changed\n", module->path.c_str(), count);
    }
}

/** The game's own values again, where nobody has written something else since. */
void Restore(Module* module) {
    for (const auto& [at, change] : module->changes) {
        if (memcmp(at, change.now.data(), change.now.size()) == 0) {
            memcpy(at, change.before.data(), change.before.size());
        }
    }
    module->changes.clear();
}

void ReadLines(State& state) {
    state.isRead = true;
    state.lines.clear();
    state.problems.clear();
    state.told.clear();
    if (!AreModsUsed()) {
        return;
    }
    const std::vector<Mod>& mods = GetMods();
    for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod) {
        if (!mod->isOn) {
            continue;
        }
        int count = 0;
        VisitFiles(*mod, [&](const std::string& file, const std::string& text) {
            for (const port_patch::Line& read : port_patch::readLines(text)) {
                Line line;
                line.mod = mod->name;
                line.place = file + ":" + std::to_string(read.number);
                std::string why = "expected \"target = value\"";
                if (!read.ok || !ReadTarget(read.target, &line, &why) || !ReadValue(read.value, &line.value, &why) || !CheckValue(line, &why)) {
                    Complain(state, line.mod, line.place, why);
                } else if (state.lines.size() < LINES_MAX) {
                    state.lines.push_back(std::move(line));
                    count++;
                }
            }
        });
        if (count > 0) {
            fprintf(stderr, "[mods] %s: %d lines of patches\n", mod->name.c_str(), count);
        }
    }
}

}  // namespace

void ReadPatches() {
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    ReadLines(state);
    for (auto& [elf, module] : state.modules) {
        Restore(&module);
        ApplyAll(state, *elf, &module);
    }
}

void MoveTable(const void* from, size_t size, void* to) {
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    const u8* const begin = static_cast<const u8*>(from);
    for (auto& [elf, module] : state.modules) {
        decltype(module.changes) moved;
        for (auto& [at, change] : module.changes) {
            moved[at >= begin && at < begin + size ? static_cast<u8*>(to) + (at - begin) : at] = std::move(change);
        }
        module.changes = std::move(moved);
    }
}

std::vector<std::string> GetPatchTargets(const Mod& mod) {
    std::vector<std::string> targets;
    VisitFiles(mod, [&targets](const std::string&, const std::string& text) {
        for (const port_patch::Line& line : port_patch::readLines(text)) {
            if (line.ok) {
                targets.push_back(line.target);
            }
        }
    });
    return targets;
}

std::string GetPatchProblem(const std::string& mod) {
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto found = state.problems.find(mod);
    return found != state.problems.end() ? found->second : "";
}

std::string PeekPatch(const std::string& target) {
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    Line line;
    std::string why;
    if (!ReadTarget(target, &line, &why)) {
        return "";
    }
    for (const auto& [elf, module] : state.modules) {
        for (const Row& row : FindRows(*elf, module.path, *line.table)) {
            if (!Fits(line, row)) {
                continue;
            }
            const u8* const at = row.bytes + line.field->offset + static_cast<size_t>(std::max(line.index, 0)) * line.field->size;
            u64 bits = 0;
            memcpy(&bits, at, line.field->size);
            f32 real;
            memcpy(&real, at, sizeof(real));
            switch (line.field->kind) {
            case PATCH_WHOLE: return std::to_string(bits);
            case PATCH_SIGNED: return std::to_string(static_cast<s64>(bits << (64 - 8 * line.field->size)) >> (64 - 8 * line.field->size));
            case PATCH_REAL: return std::to_string(real);
            case PATCH_TEXT: return GetText(at) != nullptr ? GetText(at) : "(none)";
            }
        }
    }
    return "";
}

std::map<std::string, std::set<std::string>> GetRowNames() {
    std::map<std::string, std::set<std::string>> names;
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    for (const auto& [elf, module] : state.modules) {
        for (const PatchTable& table : GetPatchTables()) {
            for (const Row& row : FindRows(*elf, module.path, table)) {
                if (!row.names.empty()) {
                    names[table.name].insert(row.names.front());
                }
            }
        }
    }
    return names;
}

}  // namespace mods
}  // namespace pce

using namespace pce::mods;

/** A file with tables was loaded, on the thread that loads (fs::ElfFile). Nothing has read it yet. */
void pce_OnTablesLoaded(const fs::Elf* elf, const char* path) {
    AddNewRooms(elf, path);
    const bool isWanted = path != nullptr && std::any_of(GetPatchTables().begin(), GetPatchTables().end(), [path](const PatchTable& table) { return strstr(path, table.file) != nullptr; });
    if (!isWanted) {
        return;
    }
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.isRead) {
        ReadLines(state);
    }
    Module& module = state.modules[elf];
    module = Module();
    module.path = path;
    ApplyAll(state, *elf, &module);
}

/** Its memory goes. */
void pce_OnTablesGone(const fs::Elf* elf) {
    ForgetNewRooms(elf);
    State& state = GetState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.modules.erase(elf);
}
