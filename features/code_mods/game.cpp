#include "game.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>

#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "snd/fnd/string_find.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/player/player.h"

namespace pouch {
// The numbers of the story's events by name (game/src/pouch/script.cpp).
extern __attribute__((visibility("hidden"))) snd::fnd::StringFind<s32> s_GswEventTable;
}  // namespace pouch

namespace pce {
namespace code_mods {
namespace game {
namespace {

namespace btl = wld::btl;
using pouch::g_PouchData;

const int STAT_LIMIT = 999;
const size_t MESSAGE_SIZE_MAX = 8u << 20;  // letters of all texts that mods have set
const size_t MESSAGE_LENGTH_MAX = 4000;    // and of one
const f32 PLACE_LIMIT = 100000.0f;         // far outside of every map
// New flags and words go into the player's file, which has a fixed size: a mod that makes up names without end would
// spoil it. This many take about half of it.
const size_t FLAG_COUNT_MAX = 10000, WORD_COUNT_MAX = 2000, FLAG_NAME_MAX = 40;

s16 Limit(int value, int minimum, int maximum) { return static_cast<s16>(value < minimum ? minimum : value > maximum ? maximum : value); }

btl::unit::BTLUNIT* FindUnit(int id) { return IsInBattle() ? btl::g_BattleWork->getUnit(id) : nullptr; }

/** What a battle and the pouch both hold of Mario goes to both. */
btl::unit::BTLUNIT* FindMario() { return IsInBattle() ? btl::g_BattleWork->getMario() : nullptr; }

bool IsItem(const std::string& name) { return !name.empty() && name != pouch::ITEM_NULL; }

bool IsNewNameGood(const char* name) {
    const size_t length = strlen(name);
    return length > 0 && length <= FLAG_NAME_MAX &&
           std::all_of(name, name + length, [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

template <size_t COUNT>
void Add(std::vector<std::string>* names, const std::string (&bag)[COUNT]) {
    for (const std::string& name : bag) {
        if (IsItem(name)) {
            names->push_back(name);
        }
    }
}

}  // namespace

bool IsReady() { return features::IsInGame() && g_PouchData != nullptr; }

int GetStat(int stat) {
    if (!IsReady()) {
        return -1;
    }
    const pouch::PouchData& pouch = *g_PouchData;
    const btl::unit::BTLUNIT* mario = FindMario();
    switch (stat) {
    case STAT_COINS: return pouch.coin;
    case STAT_HP: return mario != nullptr ? mario->m_Hp : pouch.hp;
    case STAT_MAX_HP: return mario != nullptr ? mario->m_MaxHp : pouch.maxHp;
    case STAT_FP: return mario != nullptr ? mario->m_Fp : pouch.fp;
    case STAT_MAX_FP: return mario != nullptr ? mario->m_MaxFp : pouch.maxFp;
    case STAT_STAR_PIECES: return pouch.starPiece;
    case STAT_SHINE_SPRITES: return pouch.superCoin;
    case STAT_LEVEL: return pouch.level;
    case STAT_STAR_POINTS: return pouch.starPoint;
    case STAT_SP: return pouch.ap;
    case STAT_MAX_SP: return pouch.maxAp;
    case STAT_BP: return pouch.unallocatedBp;
    case STAT_MAX_BP: return pouch.maxBp;
    default: return -1;
    }
}

bool SetStat(int stat, int value) {
    if (!IsReady()) {
        return false;
    }
    pouch::PouchData& pouch = *g_PouchData;
    btl::unit::BTLUNIT* mario = FindMario();
    switch (stat) {
    case STAT_COINS:
        pouch.coin = Limit(value, 0, pouch::COIN_MAX);
        return true;
    case STAT_HP:
        // At 0 the game does not end by itself on the field, so Mario keeps 1 there.
        pouch.hp = Limit(value, mario != nullptr ? 0 : 1, GetStat(STAT_MAX_HP));
        if (mario != nullptr) {
            mario->setHp(pouch.hp);
        }
        return true;
    case STAT_FP:
        pouch.fp = Limit(value, 0, GetStat(STAT_MAX_FP));
        if (mario != nullptr) {
            mario->m_Fp = pouch.fp;
        }
        return true;
    case STAT_MAX_HP: {
        // The value is with the badges; the pouch works it out anew from the one without them.
        const int badges = pouch.maxHp - pouch.maxHpBase;
        pouch.maxHpBase = Limit(value - badges, 1, STAT_LIMIT);
        pouch.maxHp = Limit(pouch.maxHpBase + badges, 1, STAT_LIMIT);
        pouch.hp = Limit(pouch.hp, 0, pouch.maxHp);
        if (mario != nullptr) {
            mario->reviseHpFp(false);
        }
        return true;
    }
    case STAT_MAX_FP: {
        const int badges = pouch.maxFp - pouch.maxFpBase;
        pouch.maxFpBase = Limit(value - badges, 0, STAT_LIMIT);
        pouch.maxFp = Limit(pouch.maxFpBase + badges, 0, STAT_LIMIT);
        pouch.fp = Limit(pouch.fp, 0, pouch.maxFp);
        if (mario != nullptr) {
            mario->reviseHpFp(false);
        }
        return true;
    }
    case STAT_STAR_PIECES:
        pouch.starPiece = Limit(value, 0, STAT_LIMIT);
        return true;
    case STAT_SHINE_SPRITES:
        pouch.superCoin = Limit(value, 0, STAT_LIMIT);
        return true;
    default:
        return false;
    }
}

int GetRank() { return IsReady() ? g_PouchData->starRank : -1; }
int GetBootsLevel() { return IsReady() ? g_PouchData->getBootsLv() : -1; }
int GetHammerLevel() { return IsReady() ? g_PouchData->getHammerLv() : -1; }

int GetPartner() {
    const int id = IsReady() ? g_PouchData->followingParty : 0;
    return id > 0 && id < pouch::PARTY_COUNT ? id : 0;
}

bool GetPartnerStats(int id, Partner* partner) {
    if (!IsReady() || id <= 0 || id >= pouch::PARTY_COUNT) {
        return false;
    }
    const pouch::PouchParty& party = g_PouchData->party[id];
    *partner = {party.joined, party.hp, party.maxHp, party.lv};
    return true;
}

bool SetPartnerHp(int id, int hp) {
    if (!IsReady() || id <= 0 || id >= pouch::PARTY_COUNT) {
        return false;
    }
    g_PouchData->party[id].hp = Limit(hp, 0, g_PouchData->party[id].maxHp);
    if (id == GetPartner() && IsInBattle()) {
        if (btl::unit::BTLUNIT* unit = btl::g_BattleWork->getParty()) {
            unit->setHp(Limit(hp, 0, unit->m_MaxHp));
        }
    }
    return true;
}

bool GetPosition(f32 place[3]) {
    wld::fld::player::Player* mario = features::GetPlayer();
    if (mario == nullptr) {
        return false;
    }
    const math::Vec3 at = mario->getPos();
    place[0] = at.get_x();
    place[1] = at.get_y();
    place[2] = at.get_z();
    return true;
}

bool SetPosition(const f32 place[3]) {
    wld::fld::player::Player* mario = features::GetPlayer();
    if (mario == nullptr || !std::all_of(place, place + 3, [](f32 value) { return fabsf(value) <= PLACE_LIMIT; })) {  // also no NaN
        return false;
    }
    mario->setPos(place[0], place[1], place[2]);
    return true;
}

int FindItem(const char* name) {
    if (name == nullptr || !IsItem(name) || wld::fld::data::g_ItemFind.m_Count == 0) {
        return -1;
    }
    // The game's search compares the names' checksums only, and the name goes into the player's file.
    const int item = wld::fld::data::GetItemIndex(name);
    const char* found = item >= 0 ? GetItemName(item) : nullptr;
    return found != nullptr && strcmp(found, name) == 0 ? item : -1;
}

const char* GetItemName(int item) {
    static int s_Count = 0;  // a null id ends the table
    const wld::fld::item::ItemData* table = wld::fld::data::g_ItemFind.m_Count != 0 ? wld::fld::data::GetItemTable() : nullptr;
    if (table == nullptr) {
        return nullptr;
    }
    while (s_Count == 0 || table[s_Count].id != nullptr) {
        s_Count++;
    }
    return item >= 0 && item < s_Count ? table[item].id : nullptr;
}

int CountItem(const char* name) { return IsReady() && FindItem(name) >= 0 ? g_PouchData->checkItem(name) : 0; }
bool GiveItem(const char* name) { return IsReady() && FindItem(name) >= 0 && g_PouchData->getItem(name); }
bool TakeItem(const char* name) { return IsReady() && FindItem(name) >= 0 && g_PouchData->removeItem(name); }

std::vector<std::string> GetItems(Bag bag) {
    std::vector<std::string> names;
    if (IsReady()) {
        const pouch::PouchData& pouch = *g_PouchData;
        switch (bag) {
        case BAG_HELD: Add(&names, pouch.haveItems); break;
        case BAG_STORED: Add(&names, pouch.keepItems); break;
        case BAG_KEY_ITEMS: Add(&names, pouch.keyItems); break;
        case BAG_BADGES: Add(&names, pouch.haveBadges); break;
        default: Add(&names, pouch.equipBadges); break;
        }
    }
    return names;
}

int GetStory() { return IsReady() ? pouch::GswEvent().get_no() : -1; }
std::string GetStoryName() { return IsReady() ? g_PouchData->gswEvent : ""; }

bool SetStory(int number) {
    // The table can hold a name twice, so its size is not the count of the events.
    const auto& table = pouch::s_GswEventTable;
    for (int i = 0; IsReady() && i < table.m_Count; i++) {
        if (*table.m_SearchData[i].m_Data == number) {
            pouch::GswEvent().set_no_direct(number);
            return true;
        }
    }
    return false;
}

bool SetStory(const char* name) {
    // The game itself takes any name, and stops at the next look at one that doesn't exist.
    // Its search compares checksums only, and the pouch has room for 15 letters.
    const s32* number = IsReady() ? pouch::s_GswEventTable.Find(name) : nullptr;
    if (number == nullptr) {
        return false;
    }
    const std::string before = g_PouchData->gswEvent;
    pouch::GswEvent().set_no_direct(*number);
    if (strcmp(g_PouchData->gswEvent, name) != 0) {
        strcpy(g_PouchData->gswEvent, before.c_str());
        return false;
    }
    return true;
}

bool GetFlag(const char* name) { return IsReady() && pouch::g_Switch->getGswf(name); }
int GetWord(const char* name) { return IsReady() ? pouch::g_Switch->getGsw(name) : 0; }

bool SetFlag(const char* name, bool isOn) {
    if (!IsReady()) {
        return false;
    }
    auto& flags = pouch::g_Switch->m_Gswf;
    if (flags.find(name) == flags.end() && (flags.size() >= FLAG_COUNT_MAX || !IsNewNameGood(name))) {
        return false;
    }
    pouch::g_Switch->setGswf(name, isOn);
    return true;
}

bool SetWord(const char* name, int value) {
    if (!IsReady() || (!pouch::g_Switch->hasGsw(name) && (pouch::g_Switch->m_Gsw.size() >= WORD_COUNT_MAX || !IsNewNameGood(name)))) {
        return false;
    }
    pouch::g_Switch->setGsw(name, value);
    return true;
}

std::string GetMap() { return IsReady() ? std::string(g_PouchData->mapName.c_str()) : std::string(); }

std::string GetArea() {
    const std::string map = GetMap();
    return map.substr(0, map.find('_'));
}

bool IsInBattle() { return hud::IsInBattle(); }
int GetTurn() { return IsInBattle() ? btl::g_BattleWork->m_Turn : 0; }

std::vector<int> GetUnits() {
    std::vector<int> units;
    for (int id = 0; id < btl::UNIT_MAX && IsInBattle(); id++) {
        // The first unit is the battle's own, which stands for "nobody" and has no kind.
        const btl::unit::BTLUNIT* unit = FindUnit(id);
        if (unit != nullptr && unit->m_KindId != btl::UNITKIND_NULL) {
            units.push_back(id);
        }
    }
    return units;
}

bool GetUnit(int id, Unit* unit) {
    btl::unit::BTLUNIT* found = FindUnit(id);
    if (found == nullptr) {
        return false;
    }
    unit->kind = found->m_Kind;
    const btl::unit::UNITPARTS* body = found->findBodyParts();
    unit->shown = hud::GetGameText(unit->kind == "UNITKIND_PARTY_YOSHI" ? g_PouchData->getYoshiName() : body != nullptr ? body->m_Name : nullptr);
    unit->side = found->m_Belong;
    unit->level = found->m_KindId == btl::UNITKIND_MARIO ? g_PouchData->level : found->m_UnitData != nullptr ? found->m_UnitData->m_Level : 0;
    unit->hp = found->m_Hp;
    unit->maxHp = found->m_MaxHp;
    unit->fp = found->m_Fp;
    unit->maxFp = found->m_MaxFp;
    unit->place[0] = found->m_Position.get_x();
    unit->place[1] = found->m_Position.get_y();
    unit->place[2] = found->m_Position.get_z();
    return true;
}

int GetUnitSide(int id) {
    const btl::unit::BTLUNIT* unit = FindUnit(id);
    return unit != nullptr ? unit->m_Belong : -1;
}

int GetMario() { return IsInBattle() ? btl::g_BattleWork->findUnit(btl::unit::BTL_BELONG_PLAYER, btl::UNITKIND_MARIO) : -1; }

int GetPartnerUnit() {
    const btl::unit::BTLUNIT* unit = IsInBattle() ? btl::g_BattleWork->getParty() : nullptr;
    return unit != nullptr ? unit->m_Id : -1;
}

bool SetUnitHp(int id, int hp) {
    btl::unit::BTLUNIT* unit = FindUnit(id);
    if (unit == nullptr) {
        return false;
    }
    unit->setHp(Limit(hp, 0, unit->m_MaxHp));
    return true;
}

bool SetUnitMaxHp(int id, int hp) {
    btl::unit::BTLUNIT* unit = FindUnit(id);
    if (unit == nullptr) {
        return false;
    }
    unit->m_MaxHp = Limit(hp, 1, 9999);
    unit->setHp(Limit(unit->m_Hp, 0, unit->m_MaxHp));
    return true;
}

bool SetUnitFp(int id, int fp) {
    btl::unit::BTLUNIT* unit = FindUnit(id);
    if (unit == nullptr) {
        return false;
    }
    unit->m_Fp = Limit(fp, 0, unit->m_MaxFp);
    return true;
}

bool SetMessage(const char* label, const char* text) {
    // The texts of features come before the game's. Theirs can't be taken away again, so the game's own is put there. It is
    // the text as it is shown: without colours and pauses.
    static std::map<std::string, std::u16string> s_Own;
    static size_t s_Size = 0;  // every text stays in memory, for the game may still show it
    const std::u16string wide = text != nullptr ? ToWide(text) : std::u16string();
    if (*label == '\0' || wide.size() > MESSAGE_LENGTH_MAX) {
        return false;
    }
    if (text == nullptr && s_Own.count(label) == 0) {
        return true;  // it is the game's own
    }
    const std::u16string* shown = features::FindText(label);
    if (text != nullptr && shown != nullptr && *shown == wide) {
        return true;  // mods may say the same in every frame
    }
    if (s_Size + wide.size() > MESSAGE_SIZE_MAX) {
        return false;
    }
    s_Size += wide.size();
    if (s_Own.count(label) == 0) {
        const std::u16string* feature = features::FindText(label);
        s_Own[label] = feature != nullptr ? *feature : hud::GetGameText(label);
    }
    features::SetText(label, text != nullptr ? wide : s_Own[label]);
    return true;
}

std::u16string ToWide(const std::string& text) {
    // In the game's texts a control character begins a command, whose length comes after it: none may come from a mod.
    std::u16string wide = features::ToWide(text);
    std::replace_if(wide.begin(), wide.end(), [](char16_t c) { return c < 0x20 && c != u'\n'; }, u' ');
    return wide;
}

std::string ToUtf8(const std::u16string& text) {
    std::string narrow;
    for (size_t i = 0; i < text.size(); i++) {
        u32 letter = text[i];
        if (letter >= 0xd800 && letter < 0xdc00 && i + 1 < text.size()) {
            letter = 0x10000 + ((letter - 0xd800) << 10) + (text[++i] - 0xdc00);
        }
        if (letter < 0x80) {
            narrow += static_cast<char>(letter);
        } else if (letter < 0x800) {
            narrow += static_cast<char>(0xc0 | letter >> 6);
            narrow += static_cast<char>(0x80 | (letter & 0x3f));
        } else {
            if (letter < 0x10000) {
                narrow += static_cast<char>(0xe0 | letter >> 12);
            } else {
                narrow += static_cast<char>(0xf0 | letter >> 18);
                narrow += static_cast<char>(0x80 | (letter >> 12 & 0x3f));
            }
            narrow += static_cast<char>(0x80 | (letter >> 6 & 0x3f));
            narrow += static_cast<char>(0x80 | (letter & 0x3f));
        }
    }
    return narrow;
}

}  // namespace game
}  // namespace code_mods
}  // namespace pce
