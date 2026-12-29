#include "kit.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>

#include "../framework/package.h"
#include "encore/steady.h"
#include "paper_cut/text_tags.h"
#include "../framework/settings.h"
#include "encore/items.h"
#include "encore/mode_kit.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "nn/util/util_CharacterEncoding.h"
#include "pce/files.h"
#include "port/labs.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"
#include "tool_kit/tools.h"
#include "ui/hud/items.h"
#include "ui/hud/monosiri.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace modes {
namespace {

namespace item = wld::fld::item;
namespace stdfs = std::filesystem;

std::string ToNarrow(const std::u16string& text) {
    std::string narrow(text.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&narrow[0], static_cast<int>(narrow.size()), msg::AsU16(text.c_str()));
    return narrow.c_str();
}

/** The text without its tags: a tag is a mark, its group, its type, the size of its values in bytes, and the values. */
std::u16string StripTags(const u16* text) {
    std::u16string plain;
    for (; text != nullptr && *text != 0; text++) {
        if (*text == LMS_CHAR_TAG) {
            text += 3 + text[3] / sizeof(u16);
        } else if (*text == LMS_CHAR_TAG_END) {
            text += 2;
        } else {
            plain.push_back(static_cast<char16_t>(*text));
        }
    }
    return plain;
}

std::vector<void (*)(bool)>& GetFrameFunctions() {
    static std::vector<void (*)(bool)> s_Functions;
    return s_Functions;
}
std::vector<void (*)(const Battle&)>& GetBattleFunctions() {
    static std::vector<void (*)(const Battle&)> s_Functions;
    return s_Functions;
}
std::vector<void (*)(const std::string&, const std::string&)>& GetGoalFunctions() {
    static std::vector<void (*)(const std::string&, const std::string&)> s_Functions;
    return s_Functions;
}

const item::ItemData* GetItemTable() {
    wld::res::ResElf* elf = g_Wld != nullptr ? g_Wld->m_ItemData.getAs<wld::res::ResElf>() : nullptr;
    return elf != nullptr && elf->m_File != nullptr ? static_cast<const item::ItemData*>(elf->getSymbol("wld::fld::data::s_Data")) : nullptr;
}

/** The log's table; `count` becomes the number of its entries. */
const ui::hud::MonosiriData* GetTattleTable(int* count) {
    wld::res::ResElf* elf = wld::btl::data::g_EnemyDataRes.getAs<wld::res::ResElf>();
    if (elf == nullptr || elf->m_File == nullptr) {
        *count = 0;
        return nullptr;
    }
    *count = *static_cast<const s32*>(elf->getSymbol("wld::btl::data::s_DataNum"));
    return static_cast<const ui::hud::MonosiriData*>(elf->getSymbol("wld::btl::data::s_Data"));
}

bool IsBadgeKind(int kind) { return kind >= item::ITEM_KIND_BADGE_JUMP && kind <= item::ITEM_KIND_BADGE_OTHER; }

/** What the modes keep. A file that can't be read is never written over. */
struct Store {
    stdfs::path path;
    std::map<std::string, std::string> values;
    bool isReadable;

    Store() : path(stdfs::u8path(files::GetSaveDirectory()) / "modes.txt") {
        std::error_code error;
        const bool exists = stdfs::exists(path, error);
        std::ifstream file(path, std::ios::binary);
        isReadable = !error && (!exists || file.is_open());
        for (std::string line; std::getline(file, line);) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            const size_t equals = line.find(" = ");
            if (equals != std::string::npos) {
                values[line.substr(0, equals)] = line.substr(equals + 3);
            }
        }
    }

    /** Writes another file and puts it in this one's place, so that there is always a whole one. */
    void write() {
        if (!isReadable) {
            return;
        }
        std::error_code error;
        stdfs::create_directories(path.parent_path(), error);
        stdfs::path next = path;
        next += ".new";
        std::ofstream file(next, std::ios::binary | std::ios::trunc);
        for (const auto& value : values) {
            file << value.first << " = " << value.second << "\n";
        }
        file.close();
        if (file.fail()) {
            fprintf(stderr, "[kit] modes.txt can't be written\n");
            return;
        }
        stdfs::rename(next, path, error);
    }
};
Store& GetStore() {
    static Store s_Store;
    return s_Store;
}

bool IsFieldFree() {
    const wld::fld::StateManager* states = IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    if (states == nullptr || states->m_Current == nullptr || states->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN ||
        wld::fld::g_Manager->isBattle() || wld::fld::player::g_Manager == nullptr) {
        return false;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return static_cast<wld::fld::player::Player&>(chr).isFree();
    }
    return false;
}

Battle s_Battle;
bool s_IsBattle = false;

/** "KURIBOO" for a unit of a battle's group. The group names it as the unit tables do, in Japanese. */
std::string GetUnitKind(const char* unit) {
    const wld::btl::data::UNITFIXDATA* data = wld::btl::data::g_UnitFixDataTable.Find(unit);
    std::string kind = data != nullptr && data->m_BasicParam != nullptr ? data->m_BasicParam : unit;
    const std::string start = "ENEMY_", end = "_BASIC_PARAM";
    if (kind.compare(0, start.size(), start) == 0) {
        kind.erase(0, start.size());
    }
    if (kind.size() > end.size() && kind.compare(kind.size() - end.size(), end.size(), end) == 0) {
        kind.resize(kind.size() - end.size());
    }
    return kind;
}

/**
 * The battle that has begun, or null. While its stage loads the pouch still points to the battle before, whose enemy may
 * be gone from memory, so that only the one of the enemy that Mario has met now counts.
 */
const wld::btl::BattleSetData* GetBattleSet() {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const wld::fld::npc::Npc* enemy = static_cast<const wld::fld::npc::Npc*>(pouch->encount.entry.handle.get());
    const wld::btl::BattleSetData* set = pouch->encount.battleInfo.m_SetData;
    return enemy != nullptr && set == &enemy->m_BattleSetData ? set : nullptr;
}

/** Follows a battle from its start to its end by what the pouch and the battle say on each frame. */
void WatchBattle() {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const bool isBattle = IsInGame() && pouch != nullptr && pouch->inBattle;
    if (isBattle && !s_IsBattle) {
        s_Battle = Battle();
        s_Battle.partner = pouch->followingParty;
    }
    if (isBattle) {
        const wld::btl::BattleSetData* set = s_Battle.id.empty() ? GetBattleSet() : nullptr;
        if (set != nullptr && set->m_Group != nullptr && set->m_Group->m_Id != nullptr) {
            s_Battle.id = set->m_Group->m_Id;
            for (int i = 0; i < set->m_Group->m_UnitNum; i++) {
                const char* kind = set->m_Group->m_Units[i].m_Kind;
                if (kind != nullptr) {
                    s_Battle.kinds.push_back(GetUnitKind(kind));
                }
            }
        }
        if (wld::btl::g_BattleWork != nullptr) {
            s_Battle.turns = std::max(s_Battle.turns, static_cast<int>(wld::btl::g_BattleWork->m_Turn));
        }
    } else if (s_IsBattle && IsInGame()) {
        s_Battle.result = pouch->encount.battleInfo.m_Result;
        for (const auto& function : GetBattleFunctions()) {
            function(s_Battle);
        }
    }
    s_IsBattle = isBattle;
}

}  // namespace

Random::Random(const std::string& seed) : m_State(1469598103934665603ull) {
    for (const char c : seed) {
        m_State = (m_State ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    }
}

u32 Random::next() {
    u64 value = (m_State += 0x9e3779b97f4a7c15ull);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return static_cast<u32>((value ^ (value >> 31)) >> 32);
}

int Random::below(int count) { return count <= 1 ? 0 : static_cast<int>(next() % static_cast<u32>(count)); }

std::string MakeSeed() {
    static const char LETTERS[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
    static int s_Count = 0;
    Random random(std::to_string(pce_IsSteady() ? pce_GetSeed(0) : std::chrono::system_clock::now().time_since_epoch().count()) + "/" + std::to_string(pce_IsSteady() ? 0 : ++s_Count));
    std::string seed;
    for (int i = 0; i < 6; i++) {
        seed += LETTERS[random.below(sizeof(LETTERS) - 1)];
    }
    return seed;
}

// A "%3$s" takes the third value: a text may leave some out, and a language may have them in another order.
std::string Format(const std::string& text, const std::vector<std::string>& values) {
    std::string result;
    size_t value = 0;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '%' && i + 1 < text.size() && text[i + 1] == 's' && value < values.size()) {
            result += values[value++];
            i++;
        } else if (text[i] == '%' && i + 3 < text.size() && text[i + 1] >= '1' && text[i + 1] <= '9' && text[i + 2] == '$' && text[i + 3] == 's' &&
                   static_cast<size_t>(text[i + 1] - '1') < values.size()) {
            result += values[static_cast<size_t>(text[i + 1] - '1')];
            i += 3;
        } else {
            result += text[i];
        }
    }
    return result;
}

std::string GetText(const std::string& label) {
    if (const std::u16string* text = features::FindText(label.c_str())) {
        return ToNarrow(StripTags(msg::AsU16(text->c_str())));
    }
    const std::string text = msg::g_Manager != nullptr ? ToNarrow(StripTags(msg::g_Manager->getText(label.c_str()))) : "";
    return !text.empty() ? text : label;
}

std::string FormatLabel(const std::string& label, const std::vector<std::string>& values) { return Format(GetText(label), values); }

std::u16string MakePages(const std::string& text) { return paper_cut::ToGameText(text.c_str()); }  // (framework/fit_text.cpp breaks it)

const std::vector<Item>& GetItems() {
    static std::vector<Item> s_Items;
    const item::ItemData* const table = s_Items.empty() ? GetItemTable() : nullptr;
    for (const item::ItemData* data = table; data != nullptr && data->id != nullptr; data++) {
        // Without the features' own items: what a seed or a week gives is the same for everybody.
        if (!pce_IsNewItem(static_cast<s32>(data - table)) && data->labelName != nullptr && (IsBadgeKind(data->kind) || (data->kind >= item::ITEM_KIND_KEY_NORMAL && data->kind <= item::ITEM_KIND_USE_COOK))) {
            const std::string name = GetText(data->labelName);
            if (!name.empty() && name != data->labelName) {
                s_Items.push_back({data->id, name, data->kind, data->price, data->needBp, data->hpGain, data->fpGain});
            }
        }
    }
    return s_Items;
}

std::string GetItemName(const std::string& id) {
    const item::ItemData* data = g_Wld != nullptr && GetItemTable() != nullptr ? item::GetData(id.c_str()) : nullptr;
    return data != nullptr && data->labelName != nullptr ? GetText(data->labelName) : id;
}

bool IsBadge(const Item& item) { return IsBadgeKind(item.kind); }
bool IsUsable(const Item& item) { return item.kind >= item::ITEM_KIND_USE_NORMAL && item.kind <= item::ITEM_KIND_USE_COOK; }

const std::vector<Enemy>& GetEnemies() {
    static std::vector<Enemy> s_Enemies;
    int count = 0;
    const ui::hud::MonosiriData* data = s_Enemies.empty() ? GetTattleTable(&count) : nullptr;
    // From these numbers on the log shows "?" or "-" instead.
    const int UNKNOWN = 888;
    for (int i = 0; data != nullptr && i < count; i++) {
        if (data[i].logText == nullptr || data[i].name == nullptr || data[i].attack >= UNKNOWN || data[i].defense >= UNKNOWN) {
            continue;
        }
        const wld::btl::data::UNITDATA* unit = wld::btl::data::g_UnitDataTable.Find((std::string("ENEMY_") + data[i].kind + "_BASIC_PARAM").c_str());
        if (unit != nullptr && unit->m_MaxHp > 0 && unit->m_MaxHp < UNKNOWN) {
            s_Enemies.push_back({data[i].kind, GetText(data[i].name), unit->m_MaxHp, data[i].attack, data[i].defense});
        }
    }
    return s_Enemies;
}

bool IsTattled(const std::string& kind) { return pouch::g_Switch->getGswf(("GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_" + kind).c_str()); }

std::string GetEnemyName(const std::string& kind) {
    // (Doopliss is "?????" in the log as he is first met)
    const ui::hud::MonosiriData* data = ui::hud::GetMonosiriData(("UNITKIND_ENEMY_" + (kind == "RAMPELL" ? kind + "_LAS" : kind)).c_str());
    return data != nullptr && data->name != nullptr ? GetText(data->name) : kind;
}
std::string GetUnitName(const char* unit) {
    const std::string kind = unit != nullptr ? GetUnitKind(unit) : "";
    return !kind.empty() && ui::hud::GetMonosiriData(("UNITKIND_ENEMY_" + kind).c_str()) != nullptr ? GetEnemyName(kind) : "";
}
std::string GetEnemyText(const std::string& kind) {
    const ui::hud::MonosiriData* data = ui::hud::GetMonosiriData(("UNITKIND_ENEMY_" + kind).c_str());
    return data != nullptr && data->logText != nullptr ? GetText(data->logText) : "";
}

Count CountTattles() {
    Count result = {0, 0};
    int count = 0;
    const ui::hud::MonosiriData* data = GetTattleTable(&count);
    for (int i = 0; i < count; i++) {
        if (data[i].logText != nullptr) {
            result.all++;
            result.have += IsTattled(data[i].kind) ? 1 : 0;
        }
    }
    return result;
}

Count CountBadges() {
    Count result = {0, 0};
    for (const item::ItemData* data = GetItemTable(); data != nullptr && data->id != nullptr; data++) {
        // As in the game's own log: the golden emblem counts only once it has been found.
        const bool isFound = IsBadgeKind(data->kind) && item::IsCollected(as::string(data->id));
        if (IsBadgeKind(data->kind) && data->kindOrder >= 0 && (isFound || strcmp(data->id, "ITEM_BADGE_SUPER_EMBLEM_GOLD") != 0)) {
            result.all++;
            result.have += isFound ? 1 : 0;
        }
    }
    return result;
}

Count CountRecipes() {
    Count result = {0, 0};
    for (const item::ItemData* data = GetItemTable(); data != nullptr && data->id != nullptr; data++) {
        if (data->kind == item::ITEM_KIND_USE_COOK) {
            result.all++;
            result.have += item::IsCollected(as::string(data->id)) ? 1 : 0;
        }
    }
    return result;
}

int CountTroubles() {
    int count = 0;
    for (int i = 0; i < 50; i++) {
        char flag[32];
        snprintf(flag, sizeof(flag), "GSWF_IRI_COMP_%02d", i);
        count += pouch::g_Switch->getGswf(flag) ? 1 : 0;
    }
    return count;
}

std::string GetPartnerName(int partner) {
    const char* label = pouch::g_PouchData->getPartyName(partner);
    const std::string name = label != nullptr ? GetText(label) : "";
    return (name.empty() || name == label) && partner == pouch::PARTY_YOSHI ? "Yoshi" : name;  // (he has none before he hatches)
}

std::string GetSaved(const std::string& key) {
    const auto found = GetStore().values.find(key);
    return found != GetStore().values.end() ? found->second : "";
}

int GetSavedNumber(const std::string& key) { return atoi(GetSaved(key).c_str()); }

void Save(const std::string& key, const std::string& value) {
    if (GetSaved(key) == value) {
        return;
    }
    if (value.empty()) {
        GetStore().values.erase(key);
    } else {
        GetStore().values[key] = value;
    }
    GetStore().write();
}

void SaveNumber(const std::string& key, int value) { Save(key, std::to_string(value)); }

void AddNumbers(const std::vector<std::pair<std::string, int>>& numbers) {
    for (const auto& number : numbers) {
        GetStore().values[number.first] = std::to_string(GetSavedNumber(number.first) + number.second);
    }
    if (!numbers.empty()) {
        GetStore().write();
    }
}

bool IsShown(const std::string& mode) {
    // The folders whose name isn't Paper Cut's own of the mode ("Modes shown" on its page).
    static const std::map<std::string, const char*> s_Ids = {
        {"battle_puzzles", "puzzles"}, {"chapter_select", "chapters"}, {"exhibition", "exhibitions"}, {"glitz_career", "career"},
        {"pit_1000", "pit1000"},       {"quiz_party", "quiz"},         {"roguelike", "rogue"},        {"screening_room", "screening"},
        {"showdown", "versus"},        {"tattle_cards", "cards"},
    };
    const auto id = s_Ids.find(mode);
    return features::FindPackage(mode) != nullptr && portModeOn(id != s_Ids.end() ? id->second : mode.c_str()) != 0;
}

void AddCoins(int count) {
    s16& coins = pouch::g_PouchData->coin;
    coins = static_cast<s16>(std::max(0, std::min<int>(pouch::COIN_MAX, coins + count)));
}

int GetDay() { return static_cast<int>(pce_GetTime() / (24 * 60 * 60)); }
// 1970 began with a Thursday.
int GetWeek() { return (GetDay() + 3) / 7; }

std::string GetDate() {
    const time_t now = pce_GetTime();
    char text[16];
    strftime(text, sizeof(text), "%Y-%m-%d", gmtime(&now));
    return text;
}

std::string GetClock(int seconds) {
    char text[32];
    if (seconds >= 60 * 60) {
        snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    } else {
        snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
    }
    return text;
}

void ShowNotice(const std::string& text) {
    // (the banner of the place names is no place for a sentence: its text would run over the edges)
    tools::Notify(features::ToWide(text));
    fprintf(stderr, "[kit] notice: %s\n", text.c_str());
}

bool IsInGame() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr && wld::fld::g_Manager != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "D_GamePlay") == 0;
}

FrameFunction::FrameFunction(void (*function)(bool)) { GetFrameFunctions().push_back(function); }
BattleFunction::BattleFunction(void (*function)(const Battle&)) { GetBattleFunctions().push_back(function); }
GoalFunction::GoalFunction(void (*function)(const std::string&, const std::string&)) { GetGoalFunctions().push_back(function); }

const Battle& GetLastBattle() { return s_Battle; }

void ReportGoal(const std::string& mode, const std::string& goal) {
    fprintf(stderr, "[kit] goal %s.%s\n", mode.c_str(), goal.c_str());
    for (const auto& function : GetGoalFunctions()) {
        function(mode, goal);
    }
}

}  // namespace modes
}  // namespace pce

void pce_ModeKitFrame() {
    using namespace pce::modes;
    if (pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return;
    }
    WatchBattle();
    const bool isFree = IsFieldFree();
    for (const auto& function : GetFrameFunctions()) {
        function(isFree);
    }
}
