// The other fights of an Archipelago slot of the game's own world: its enemy and boss randomizers (port/ap_enemies.h). The
// client (ap_enemies.cpp) says which units each of the GameCube game's fights gets. This game's groups of enemies have the same
// names, so each of them is found by its name; the groups that only this game has take what the seed gave one of their area that
// is as large. As in Paper Cut, an enemy can have the HP, defence and attack of the one whose place it took, and a boss the HP
// and level.
#include "world_slot_fights.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "encore/slot_options.h"
#include "port/ap_enemies.h"
#include "port/ap_native.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/npc.h"

namespace {

using wld::btl::data::BattleGroupData;
using wld::btl::data::ENTRYUNIT;
using wld::btl::data::UNITDATA;
using wld::btl::data::UNITFIXDATA;
using wld::btl::data::UNITPARTSFIXDATA;
using wld::btl::data::WEAPON;
using wld::btl::unit::BTLUNIT;

/** An enemy by the number the Archipelago world has for it: this game's name, and how a group of this game places it. */
struct Kind {
    int number;
    const char* name;
    s32 work;    // ENTRYUNIT::m_UnitWork[0]
    s32 height;  // above the ground
};
const Kind KINDS[] = {
    {0x01, "クリボー", 0, 0}, {0x02, "パタクリボー", 0, 40}, {0x03, "トゲクリボー", 0, 0}, {0x04, "ヒンニャー", 0, 0}, {0x05, "ハンニャー", 0, 0},
    {0x06, "第三勢力幹部１", 0, 0}, {0x07, "門番", 0, 0}, {0x08, "ゲッソー", 0, 0}, {0x0e, "ノコノコ", 0, 0}, {0x0f, "パタパタ", 0, 40},
    {0x10, "チョロボン", 0, 0}, {0x11, "ホネノコ", 0, 0}, {0x12, "シンノスケ", 0, 0}, {0x13, "トゲダルマー", 0, 0}, {0x14, "ゴールドチョロボン", 0, 0},
    {0x16, "赤ホネノコ", 0, 0}, {0x17, "ゴンババ", 0, 0}, {0x18, "モノクロクロクモーン", 0, 40}, {0x19, "モノクロパックン", 0, 0},
    {0x1a, "モノクロシンエモン", 0, 0}, {0x1b, "パイダース", 0, 40}, {0x1c, "軍団ザコ", 0, 0}, {0x1d, "バリアーン", 0, 50}, {0x21, "ボスビビアン", 0, 0},
    {0x22, "マグナムバッテンダー", 0, 0}, {0x24, "クリクリ３兄弟", 0, 0}, {0x25, "ノコノコファイター", 0, 0}, {0x26, "パタパタファイター", 1, 40},
    {0x27, "サンボ", 0, 0}, {0x28, "ジュゲム", 0, 40}, {0x29, "トゲゾー", 0, 0}, {0x2a, "ハイパーシンノスケ", 0, 0}, {0x2b, "ボムへい", 0, 0},
    {0x2c, "ボロドー", 0, 0}, {0x2d, "ボロドーキング", 0, 0}, {0x2e, "クリムゾントゲメット", 0, 0}, {0x2f, "ウラノコ", 0, 0}, {0x30, "ウラパタ", 0, 40},
    {0x31, "赤カメック", 0, 0}, {0x33, "白カメック", 0, 0}, {0x35, "緑カメック", 1, 0}, {0x37, "ダークキーパー", 0, 0}, {0x38, "ハンマーブロス", 0, 0},
    {0x39, "ブーメランブロス", 0, 0}, {0x3a, "ファイアブロス", 0, 0}, {0x3b, "バーストワンワン", 0, 0}, {0x3c, "トゲノコエース", 0, 0},
    {0x3f, "touクッパ", 0, 0}, {0x40, "チャンピオン", 0, 0}, {0x41, "マッチョガンス", 0, 0}, {0x42, "ハイパークリボー", 0, 0},
    {0x43, "ハイパーパタクリボー", 0, 40}, {0x44, "ハイパートゲクリボー", 0, 0}, {0x45, "パンジーさん", 0, 0}, {0x46, "きらめくパンジーさん", 0, 0},
    {0x47, "ハイパーシンエモン", 0, 0}, {0x48, "メット", 0, 0}, {0x49, "トゲメット", 0, 0}, {0x4a, "バサバサ", 0, 130}, {0x4b, "テレサ", 0, 0},
    {0x4c, "アトミックテレサ", 0, 20}, {0x4d, "ランペル", 0, 0}, {0x4f, "ニセマリオ", 0, 0}, {0x54, "エルモス", 0, 40}, {0x55, "バブル", 0, 40},
    {0x56, "グリーンチョロボン", 0, 0}, {0x57, "フラワーチョロボン", 0, 0}, {0x58, "ポイズンパックン", 0, 0}, {0x59, "パタメット", 0, 40},
    {0x5a, "キラー大砲", 0, 0}, {0x5c, "ヘビーボム", 0, 0}, {0x5d, "コルテス", 0, 0}, {0x67, "クロクモーン", 0, 40}, {0x68, "サンボマミー", 0, 0},
    {0x69, "パタトゲメット", 0, 40}, {0x6a, "パープルテレサ", 0, 0}, {0x6b, "モアモア", 0, -20}, {0x70, "ブリザード", 0, 40},
    {0x71, "アイスパックン", 0, 0}, {0x72, "シンエモン", 0, 0}, {0x73, "バリアーンZ", 0, 50}, {0x75, "バリアーンカスタム", 0, 50},
    {0x77, "軍団ザコ魔法使い", 0, 0}, {0x78, "軍団ザコエリート", 0, 0}, {0x79, "マグナムバッテンダーmkII", 0, 0}, {0x7b, "バサバサチュルル", 1, 130},
    {0x7c, "ファントム", 0, 0}, {0x7d, "スーパーキラー大砲", 0, 0}, {0x7f, "ワンワン", 0, 0}, {0x80, "スーパーマホーン", 0, 0}, {0x82, "カロン", 0, 0},
    {0x83, "黒カロン", 0, 0}, {0x84, "ブンババ", 0, 0}, {0x87, "ランペル(las)", 0, 0}, {0x90, "クッパ", 0, 0}, {0x92, "バッテンリーダー", 0, 0},
    {0x94, "ブラックピーチ", 0, 0}, {0x95, "ブラックピーチ", 1, 0}, {0x99, "ヤミクリボー", 0, 0}, {0x9a, "ヤミパタクリボー", 0, 40},
    {0x9b, "ヤミトゲクリボー", 0, 0}, {0x9c, "ヤミノコ", 0, 0}, {0x9d, "ヤミパタ", 0, 40}, {0x9e, "バッジボロドー", 0, 0},
    {0x9f, "ハイパージュゲム", 0, 40}, {0xa1, "マホーン", 0, 0}, {0xa2, "パックンフラワー", 0, 0}, {0xa3, "ヘンニャー", 0, 0},
    {0xa4, "チュランタラー", 0, 40}, {0xa5, "ヤミトゲダルマ", 0, 0}, {0xa6, "ドクガッスン", 0, 40}, {0xa7, "バサバサグリーン", 1, 130},
    {0xa8, "ジャイアントボム", 0, 0}, {0xa9, "マホーンカスタム", 0, 0}, {0xab, "ゾンババ", 0, 0},
};

const Kind* FindKind(int number) {
    const Kind* const found = std::find_if(std::begin(KINDS), std::end(KINDS), [&](const Kind& kind) { return kind.number == number; });
    return found != std::end(KINDS) ? found : nullptr;
}

struct Fight {
    std::string name;       // this game's: "gor_00_01_off_1"
    std::string statsFrom;  // the group whose enemies set the stats
    bool isBoss = false;
    std::vector<int> units, own;  // the seed's, and those of the table
    bool isChanged() const { return units != own; }
};
std::vector<Fight> s_Fights;
bool s_IsOn = false;
bool s_ScalesEnemies = false, s_ScalesBosses = false, s_IsBossWeaker = false;

/** A group made for a fight. An enemy of the room points to it, so it is kept. */
struct Made {
    BattleGroupData group;
    ENTRYUNIT units[PORT_AP_ENEMIES_UNITS];
    std::string was[PORT_AP_ENEMIES_UNITS];  // the kind it took the place of, "" for one that stays
    bool isBoss = false;
};
std::map<std::string, Made> s_Made;

/** "btlgrp_gor_gor_00_01_off_1" is the group gor_00_01_off_1 here, and some have the area only once. */
bool IsName(const std::string& gamecube, const char* name) {
    const char START[] = "btlgrp_";
    const size_t start = sizeof(START) - 1;
    if (gamecube.compare(0, start, START) != 0) {
        return false;
    }
    if (gamecube.compare(start, std::string::npos, name) == 0) {
        return true;
    }
    const size_t area = gamecube.find('_', start);
    return area != std::string::npos && gamecube.compare(area + 1, std::string::npos, name) == 0;
}

u32 Hash(const char* text) {
    u32 hash = 2166136261u;
    for (; *text != '\0'; text++) {
        hash = (hash ^ static_cast<u8>(*text)) * 16777619u;
    }
    return hash ^ (hash >> 15);
}

const Fight* FindFight(const BattleGroupData& group) {
    for (const Fight& fight : s_Fights) {
        if (IsName(fight.name, group.name)) {
            return &fight;
        }
    }
    // One that is new here. Those with a scene or a lesson stay as they are.
    if ((group.flags & ~wld::fld::npc::NPC_ENCOUNT_NO_FIRST_STRIKE_SKIP) != 0 || strncmp(group.name, "tou", 3) == 0) {
        return nullptr;
    }
    std::vector<const Fight*> like;
    for (const Fight& fight : s_Fights) {
        if (!fight.isBoss && fight.name.compare(7, 3, group.name, 3) == 0 && fight.units.size() == static_cast<size_t>(group.unitNum)) {
            like.push_back(&fight);
        }
    }
    return like.empty() ? nullptr : like[Hash(group.name) % like.size()];
}

f32 GetDepth(f32 x) { return x < 20.0f ? -20.0f : x < 60.0f ? -10.0f : x < 100.0f ? 0.0f : x < 140.0f ? 10.0f : 20.0f; }

void Place(ENTRYUNIT* unit, const Kind& kind) {
    unit->m_Name = kind.name;
    unit->m_Position.set_y(static_cast<f32>(kind.height));
    memset(unit->m_UnitWork, 0, sizeof(unit->m_UnitWork));
    unit->m_UnitWork[0] = kind.work;
}

bool Make(const Fight& fight, const BattleGroupData& group, Made* made) {
    const ENTRYUNIT* const own = reinterpret_cast<const ENTRYUNIT*>(group.units);
    if (group.unitNum <= 0 || group.unitNum > PORT_AP_ENEMIES_UNITS || own == nullptr) {
        return false;
    }
    made->group = group;
    made->isBoss = fight.isBoss;
    int count = 0;
    if (fight.units.size() == fight.own.size() && static_cast<int>(fight.own.size()) < group.unitNum) {
        // Those the table doesn't name stay, as the crowd beside a boss.
        std::vector<bool> isUsed(static_cast<size_t>(group.unitNum));
        for (; count < group.unitNum; count++) {
            made->units[count] = own[count];
            made->was[count].clear();
        }
        for (size_t i = 0; i < fight.units.size(); i++) {
            const Kind* const before = FindKind(fight.own[i]);
            const Kind* const now = FindKind(fight.units[i]);
            size_t place = 0;
            while (place < isUsed.size() && (isUsed[place] || before == nullptr || strcmp(own[place].m_Name, before->name) != 0)) {
                place++;
            }
            if (place < isUsed.size() && now != nullptr) {
                isUsed[place] = true;
                Place(&made->units[place], *now);
                made->was[place] = own[place].m_Name;
            }
        }
    } else {
        const bool isSame = static_cast<int>(fight.units.size()) == group.unitNum;
        for (size_t i = 0; i < fight.units.size() && count < PORT_AP_ENEMIES_UNITS; i++) {
            const Kind* const now = FindKind(fight.units[i]);
            const s32 like = std::min(static_cast<s32>(i), group.unitNum - 1);
            ENTRYUNIT& unit = made->units[count];
            unit = own[like];
            if (now != nullptr) {
                Place(&unit, *now);
            } else if (static_cast<s32>(i) >= group.unitNum) {
                continue;
            }
            if (!isSame) {
                const f32 x = 90.0f + (static_cast<f32>(i) - static_cast<f32>(fight.units.size() - 1) * 0.5f) * 40.0f;
                unit.m_Position.set_x(x);
                unit.m_Position.set_z(GetDepth(x));
            }
            // The stats are those of the group itself, or of the formation that the seed copied.
            const Fight* from = &fight;
            for (const Fight& other : s_Fights) {
                if (fight.statsFrom != fight.name && other.name == fight.statsFrom) {
                    from = &other;
                    break;
                }
            }
            const Kind* const before = from != &fight && i < from->own.size() ? FindKind(from->own[i]) : nullptr;
            made->was[count] = before != nullptr ? before->name : static_cast<s32>(i) < group.unitNum ? own[i].m_Name : "";
            count++;
        }
    }
    made->group.unitNum = count;
    return count > 0;
}

const UNITDATA* GetUnitData(const UNITFIXDATA* fix) { return fix != nullptr ? wld::btl::data::g_UnitDataTable.Find(fix->m_BasicParam) : nullptr; }

/** The strongest attack of a kind that always does the same damage. A weapon is named after its owner. */
int GetAttack(const UNITDATA* data) {
    const auto getStem = [](const char* name) {
        const std::string text = name;  // "ENEMY_KURIBOO_BASIC_PARAM"
        const size_t end = text.find("_BASIC_PARAM");
        return text.compare(0, 6, "ENEMY_") == 0 && end != std::string::npos ? "ENEMY_WEAPON_" + text.substr(6, end - 6) + "_" : std::string();
    };
    static std::set<std::string> s_Stems;
    const auto& units = wld::btl::data::g_UnitDataTable;
    if (s_Stems.empty()) {
        for (int i = 0; i < units.m_Count; i++) {
            const UNITDATA* const unit = units.m_Sorted[i]->m_Data;
            const std::string stem = unit != nullptr && unit->m_Name != nullptr ? getStem(unit->m_Name) : "";
            if (!stem.empty()) {
                s_Stems.insert(stem);
            }
        }
    }
    const std::string own = getStem(data->m_Name);
    s64 best = 0;
    const auto& weapons = wld::btl::data::g_WeaponTable;
    for (int i = 0; !own.empty() && i < weapons.m_Count; i++) {
        const WEAPON* const weapon = weapons.m_Sorted[i]->m_Data;
        if (weapon == nullptr || weapon->m_Name == nullptr || strncmp(weapon->m_Name, own.c_str(), own.size()) != 0 ||
            weapon->m_DamageFunction == nullptr || strcmp(weapon->m_DamageFunction, "weaponGetPowerDefault") != 0) {
            continue;
        }
        // "TOGENOKO_ACE_ATTACK" isn't the plain one's.
        const std::string name = weapon->m_Name;
        const bool isOther = std::any_of(s_Stems.begin(), s_Stems.end(), [&](const std::string& stem) {
            return stem.size() > own.size() && name.compare(0, stem.size(), stem) == 0;
        });
        if (!isOther && weapon->m_RawPower[0] < 100) {
            best = std::max(best, weapon->m_RawPower[0]);
        }
    }
    return static_cast<int>(best);
}

/** The defence of a kind's body against a plain hit. */
int GetDefence(const UNITFIXDATA* fix) {
    const UNITPARTSFIXDATA* const parts = fix->m_Parts != nullptr ? wld::btl::data::g_UnitPartsFixDataTable.Find(fix->m_Parts) : nullptr;
    for (int i = 0; parts != nullptr && i < fix->m_PartsNum; i++) {
        if ((parts[i].m_Attribute & wld::btl::unit::PARTSATTR_Body) != 0 && parts[i].m_Defence != nullptr) {
            const s32* const defence = wld::btl::data::g_DefenceTable.Find(parts[i].m_Defence);
            return defence != nullptr ? defence[wld::btl::unit::DEFENCE_NORMAL] : 0;
        }
    }
    return 0;
}

/** An enemy of the battle that has another's stats. */
struct Scaled {
    const BTLUNIT* unit;
    int wasAttack, nowAttack;
    int defence;  // added to its own
};
std::vector<Scaled> s_Scaled;

const Scaled* FindScaled(const BTLUNIT* unit) {
    for (const Scaled& scaled : s_Scaled) {
        if (scaled.unit == unit) {
            return &scaled;
        }
    }
    return nullptr;
}

}  // namespace

namespace pce {
namespace paper_cut {

const BattleGroupData* ChangeSlotFight(const BattleGroupData* group) {
    if (!s_IsOn || portApNativeOn() == 0 || group == nullptr || group->name == nullptr) {
        return nullptr;
    }
    const Fight* const fight = FindFight(*group);
    if (fight == nullptr || !fight->isChanged()) {
        return nullptr;
    }
    Made made;
    if (!Make(*fight, *group, &made)) {
        return nullptr;
    }
    Made& kept = s_Made[group->name];
    kept = made;
    kept.group.units = reinterpret_cast<const BattleGroupData::Unit*>(kept.units);
    std::string units;
    for (s32 i = 0; i < kept.group.unitNum; i++) {
        units += std::string(i > 0 ? ", " : "") + kept.units[i].m_Name;
    }
    fprintf(stderr, "[ap] enemies: %s (%s): %s\n", group->name, fight->isBoss ? "boss" : "encounter", units.c_str());
    return &kept.group;
}

}  // namespace paper_cut
}  // namespace pce

void pce_SlotUnitEntry(BTLUNIT* unit, const ENTRYUNIT* entry) {
    s_Scaled.erase(std::remove_if(s_Scaled.begin(), s_Scaled.end(), [&](const Scaled& scaled) { return scaled.unit == unit; }), s_Scaled.end());
    if (!s_IsOn || portApNativeOn() == 0) {
        return;
    }
    for (const auto& pair : s_Made) {
        const Made& made = pair.second;
        if (entry < made.units || entry >= made.units + PORT_AP_ENEMIES_UNITS) {
            continue;
        }
        const std::string& wasName = made.was[entry - made.units];
        auto& table = wld::btl::data::g_UnitFixDataTable;
        const UNITFIXDATA* const wasFix = wasName.empty() ? nullptr : table.Find(wasName.c_str());
        const UNITFIXDATA* const nowFix = table.Find(entry->m_Name);
        const UNITDATA* const was = GetUnitData(wasFix);
        const UNITDATA* const now = GetUnitData(nowFix);
        if (was == nullptr || now == nullptr || was == now || !(made.isBoss ? s_ScalesBosses : s_ScalesEnemies)) {
            return;
        }
        if (was->m_MaxHp > 0 && now->m_MaxHp > 0) {
            // In proportion: what the difficulty made of it stays.
            int hp = (unit->m_BaseMaxHp * was->m_MaxHp + now->m_MaxHp / 2) / now->m_MaxHp;
            if (made.isBoss && s_IsBossWeaker && strcmp(entry->m_Name, "コルテス") == 0) {
                hp = (hp + 2) / 3;  // his three phases add up to the fight's
            }
            unit->m_BaseMaxHp = unit->m_MaxHp = unit->m_Hp = static_cast<s16>(std::clamp(hp, 1, 9999));
        }
        if (made.isBoss) {
            fprintf(stderr, "[ap] enemies: %s has %s's stats: HP %d\n", entry->m_Name, wasName.c_str(), unit->m_MaxHp);
            return;
        }
        const Scaled scaled = {unit, GetAttack(was), GetAttack(now), GetDefence(wasFix) - GetDefence(nowFix)};
        s_Scaled.push_back(scaled);
        fprintf(stderr, "[ap] enemies: %s has %s's stats: HP %d, attack %d for %d, defence %+d\n", entry->m_Name, wasName.c_str(),
                unit->m_MaxHp, scaled.wasAttack, scaled.nowAttack, scaled.defence);
        return;
    }
}

s32 pce_ChangeSlotAttack(const BTLUNIT* attacker, const WEAPON* weapon, s32 damage) {
    const Scaled* const scaled = s_Scaled.empty() ? nullptr : FindScaled(attacker);
    if (scaled == nullptr || damage <= 0 || scaled->wasAttack <= 0 || scaled->nowAttack <= 0 || weapon->m_DamageFunction == nullptr ||
        strcmp(weapon->m_DamageFunction, "weaponGetPowerDefault") != 0 || (weapon->m_ItemId != nullptr && strcmp(weapon->m_ItemId, "ITEM_NULL") != 0)) {
        return damage;
    }
    return std::max(1, (damage * scaled->wasAttack + scaled->nowAttack / 2) / scaled->nowAttack);
}

s32 pce_ChangeSlotDefence(const BTLUNIT* target, s32 defence) {
    const Scaled* const scaled = s_Scaled.empty() ? nullptr : FindScaled(target);
    return scaled != nullptr && scaled->defence != 0 ? std::max(0, defence + scaled->defence) : defence;
}

extern "C" {

// A group is known by its name alone here.
const void* portApEnemiesFind(const char* rel, const char* name) {
    static std::set<std::string> s_Names;
    return strncmp(name, "btlgrp_", 7) == 0 ? s_Names.insert(name).first->c_str() : nullptr;
}

void portApEnemiesClear(void) {
    s_IsOn = false;
    s_Fights.clear();
    s_Scaled.clear();
}

void portApEnemiesSetOptions(int, int, int statScaling, int, int bossStatScaling, int bossNerfs) {
    s_ScalesEnemies = statScaling != 0;
    s_ScalesBosses = bossStatScaling != 0;
    s_IsBossWeaker = bossNerfs != 0;
}

int portApEnemiesAddFight(struct BattleGroupSetup* group, const char* name, const char*, int boss, const unsigned char* ids, int count,
                          const struct BattleGroupSetup* statsFrom, const unsigned char* tableIds, int tableCount) {
    if (group == nullptr || name == nullptr || count <= 0 || count > PORT_AP_ENEMIES_UNITS || tableCount <= 0) {
        return 0;
    }
    Fight fight;
    fight.name = name;
    fight.statsFrom = statsFrom != nullptr ? reinterpret_cast<const char*>(statsFrom) : name;
    fight.isBoss = boss != 0;
    fight.units.assign(ids, ids + count);
    fight.own.assign(tableIds, tableIds + tableCount);
    s_Fights.push_back(fight);
    return 1;
}

// The weapons are looked up when a battle asks for them.
void portApEnemiesAddWeapons(const void*, const void* const*, int) {}

int portApEnemiesCommit(void) {
    int changed = 0;
    for (const Fight& fight : s_Fights) {
        changed += fight.isChanged() ? 1 : 0;
    }
    s_IsOn = changed > 0;
    fprintf(stderr, "[ap] enemies: %d of %d fights changed (stats: enemies %s, bosses %s)\n", changed, static_cast<int>(s_Fights.size()),
            s_ScalesEnemies ? "on" : "off", s_ScalesBosses ? "on" : "off");
    return changed;
}

}  // extern "C"
