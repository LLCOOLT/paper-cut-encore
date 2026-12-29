// The area traits of Remix and Master Quest: what a set's "enemy" lines give the enemies of an area. They have more HP or
// harder attacks, their attacks leave a status, or they start the battle with one. A line for the area counts before one for
// every area.
#include <string.h>

#include <algorithm>
#include <list>
#include <string>
#include <vector>

#include "../../libs/lua/src/lua.h"
#include "adventure_core/core.h"
#include "bosses.h"
#include "code_mods/lua_host.h"
#include "encore/adventure.h"
#include "encore/features.h"
#include "framework/package.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "port/remix2.h"
#include "pouch/pouch.h"
#include "remix.h"
#include "sets.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"
#include "wld/btl/unit/unit_fix_data.h"

namespace pce {
namespace remix {
namespace {

using namespace wld::btl;
using wld::btl::data::WEAPON;

bool IsEnemy(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_KindId == UNITKIND_ENEMY;
}

const Trait* FindOwnTrait(const BTLUNIT* unit) {
    const std::vector<Trait>& traits = GetTraits();
    if (traits.empty() || !IsEnemy(unit) || !adventure::IsOwnFile() || adventure::IsLesson() || pouch::g_PouchData == nullptr) {
        return nullptr;
    }
    const Trait* found = nullptr;
    for (const Trait& trait : traits) {
        const bool isHere = strncmp(pouch::g_PouchData->mapName.c_str(), trait.area.c_str(), 3) == 0;
        if ((isHere || trait.area.empty()) && IsKind(unit, trait.kind)) {
            if (isHere && !trait.area.empty()) {
                return &trait;
            }
            found = &trait;
        }
    }
    return found;
}

/** What the mods in Lua have made of an enemy's trait, for as long as the battle lasts. */
struct ByMods {
    const BTLUNIT* unit;
    s32 id;
    Trait trait;
};
std::list<ByMods> s_ByMods;

const Trait* FindTrait(const BTLUNIT* unit) {
    for (const ByMods& changed : s_ByMods) {
        if (changed.unit == unit && changed.id == unit->m_Id) {
            return &changed.trait;
        }
    }
    return FindOwnTrait(unit);
}

void PushStatuses(lua_State* L, const char* name, const std::vector<TraitStatus>& statuses) {
    lua_newtable(L);
    for (size_t i = 0; i < statuses.size(); i++) {
        lua_newtable(L);
        const std::pair<const char*, s32> fields[] = {
            {"status", statuses[i].status}, {"chance", statuses[i].chance}, {"turns", statuses[i].turns}, {"strength", statuses[i].strength}};
        for (const auto& field : fields) {
            lua_pushinteger(L, field.second);
            lua_setfield(L, -2, field.first);
        }
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, name);
}

/** A whole number of a table, within its limits; `fallback` when there is none. */
s32 ReadNumber(lua_State* L, int table, const char* name, s32 least, s32 most, s32 fallback) {
    lua_getfield(L, table, name);
    const lua_Number number = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : fallback;
    lua_pop(L, 1);
    return number == number ? static_cast<s32>(std::min<lua_Number>(std::max<lua_Number>(number, least), most)) : fallback;
}

void ReadStatuses(lua_State* L, int table, const char* name, std::vector<TraitStatus>* statuses) {
    statuses->clear();
    if (lua_getfield(L, table, name) == LUA_TTABLE) {
        const int list = lua_gettop(L);
        for (lua_Integer i = 1; i <= 2 && lua_rawgeti(L, list, i) == LUA_TTABLE; i++) {
            const int line = lua_gettop(L);
            const s32 status = ReadNumber(L, line, "status", -1, STATUS_COUNTER, -1);
            if (status >= 0) {
                statuses->push_back({status, ReadNumber(L, line, "chance", 0, 100, 100), ReadNumber(L, line, "turns", 1, 99, 1), ReadNumber(L, line, "strength", 0, 99, 1)});
            }
            lua_settop(L, list);
        }
    }
    lua_settop(L, table);
}

/** The event "enemy_changes", once for each enemy that enters an ordinary fight. */
void AskMods(const BTLUNIT* unit) {
    s_ByMods.remove_if([unit](const ByMods& changed) { return changed.unit == unit; });
    if (!IsEnemy(unit) || IsBoss(unit) || pouch::g_PouchData == nullptr || adventure::IsLesson() || !code_mods::lua::IsHeard("enemy_changes")) {
        return;
    }
    const Trait* const own = FindOwnTrait(unit);
    s_ByMods.push_back({unit, unit->m_Id, own != nullptr ? *own : Trait()});
    Trait& trait = s_ByMods.back().trait;
    const std::string area = std::string(pouch::g_PouchData->mapName.c_str()).substr(0, 3), kind = unit->m_Kind;
    code_mods::lua::ChangeTable(
        "enemy_changes",
        [&](lua_State* L) {
            lua_pushstring(L, area.c_str());
            lua_pushstring(L, kind.c_str());
            lua_newtable(L);
            const std::pair<const char*, s32> fields[] = {
                {"hp_add", trait.hpAdded}, {"hp_percent", trait.hpPercent}, {"atk_add", trait.attackAdded}, {"element", trait.element}};
            for (const auto& field : fields) {
                lua_pushinteger(L, field.second);
                lua_setfield(L, -2, field.first);
            }
            lua_pushboolean(L, trait.isPiercing);
            lua_setfield(L, -2, "pierce");
            PushStatuses(L, "hit", trait.hits);
            PushStatuses(L, "start", trait.starts);
            return 3;
        },
        [&](lua_State* L) {
            const int table = lua_gettop(L);
            trait.hpAdded = ReadNumber(L, table, "hp_add", -9999, 9999, 0);
            trait.hpPercent = ReadNumber(L, table, "hp_percent", 1, 9999, 100);
            trait.attackAdded = ReadNumber(L, table, "atk_add", -99, 99, 0);
            trait.element = ReadNumber(L, table, "element", -1, 5, -1);
            lua_getfield(L, table, "pierce");
            trait.isPiercing = lua_toboolean(L, -1) != 0 && !(lua_isinteger(L, -1) && lua_tointeger(L, -1) == 0);
            lua_pop(L, 1);
            ReadStatuses(L, table, "hit", &trait.hits);
            ReadStatuses(L, table, "start", &trait.starts);
        });
}

void Raise(s32* rate, s32* turns, const TraitStatus& status) {
    if (status.chance > *rate) {
        *rate = status.chance;
        *turns = std::max(*turns, status.turns);
    }
}

void RaiseChange(s32* rate, s32* turns, s32* strength, const TraitStatus& status) {
    // An attack that changes the same thing already keeps its own.
    if (*rate <= 0) {
        *rate = status.chance;
        *turns = status.turns;
        *strength = -std::max(1, status.strength);
    }
}

void AddHit(WEAPON* weapon, const TraitStatus& status) {
    switch (status.status) {
    case STATUS_SLEEP:
        Raise(&weapon->m_SleepRate, &weapon->m_SleepTurn, status);
        break;
    case STATUS_STAN:
        Raise(&weapon->m_StopRate, &weapon->m_StopTurn, status);
        break;
    case STATUS_GURUGURU:
        Raise(&weapon->m_GuruguruRate, &weapon->m_GuruguruTurn, status);
        break;
    case STATUS_POISON:
        if (weapon->m_PoisonRate <= 0) {
            weapon->m_PoisonTurnMin = status.turns;
            weapon->m_PoisonStrength = std::max(1, status.strength);
        }
        Raise(&weapon->m_PoisonRate, &weapon->m_PoisonTurn, status);
        break;
    case STATUS_CONFUSION:
        Raise(&weapon->m_KonranRate, &weapon->m_KonranTurn, status);
        break;
    case STATUS_FIRE:
        Raise(&weapon->m_FireRate, &weapon->m_FireTurn, status);
        break;
    case STATUS_FREEZE:
        Raise(&weapon->m_FreezeRate, &weapon->m_FreezeTurn, status);
        break;
    case STATUS_SMALL:
        RaiseChange(&weapon->m_SizeChangeRate, &weapon->m_SizeChangeTurn, &weapon->m_SizeChangeStrength, status);
        break;
    case STATUS_YOWAYOWA:
        RaiseChange(&weapon->m_AttackChangeRate, &weapon->m_AttackChangeTurn, &weapon->m_AttackChangeStrength, status);
        break;
    case STATUS_SOFT:
        RaiseChange(&weapon->m_DefenceChangeRate, &weapon->m_DefenceChangeTurn, &weapon->m_DefenceChangeStrength, status);
        break;
    case STATUS_SLOW:
        Raise(&weapon->m_SlowRate, &weapon->m_SlowTurn, status);
        break;
    }
}

// The enemies that have entered and don't have the statuses they start with yet.
std::vector<s32> s_Entered;
void Update() {
    if (!adventure::IsInBattle() || g_BattleWork == nullptr) {
        s_Entered.clear();
        s_ByMods.clear();
        return;
    }
    // Not before the first turn: until then the units' own scripts set them up.
    if (g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN) {
        return;
    }
    if (!s_Entered.empty()) {
        for (s32 id : s_Entered) {
            if (id < 0 || id >= UNIT_MAX) {
                continue;
            }
            BTLUNIT* unit = g_BattleWork->m_Units[id];
            const Trait* trait = FindTrait(unit);
            if (trait == nullptr || unit == nullptr || unit->m_Hp <= 0) {
                continue;
            }
            for (const TraitStatus& status : trait->starts) {
                unit->setStatus(status.status, status.turns, status.strength);
            }
        }
        s_Entered.clear();
    }
}
adventure::FrameFunction s_Update(Update);

s8 ToSmall(s32 number) { return static_cast<s8>(number); }

/** Paper Cut's sentences about an enemy with this trait. */
std::u16string Describe(const Trait& trait) {
    PortMqEnemy line = {};
    line.hpAdd = static_cast<s16>(trait.hpAdded);
    line.hpPercent = static_cast<s16>(trait.hpPercent);
    line.atkAdd = ToSmall(trait.attackAdded);
    line.element = ToSmall(trait.element);
    line.pierce = trait.isPiercing ? 1 : 0;
    const auto put = [](const std::vector<TraitStatus>& from, PortMqStatus(&to)[2]) {
        for (size_t i = 0; i < 2; i++) {
            to[i] = i < from.size() ? PortMqStatus{ToSmall(from[i].status), ToSmall(from[i].chance), ToSmall(from[i].turns), ToSmall(from[i].strength)}
                                    : PortMqStatus{-1, 0, 0, 0};
        }
    };
    put(trait.hits, line.hit);
    put(trait.starts, line.start);
    return features::ToWide(portRemix2TattleText(&line));
}

/** The words in lines that a message window has room for. */
std::vector<std::u16string> Wrap(const std::u16string& text) {
    const size_t LINE = 42;
    std::vector<std::u16string> lines(1);
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(u' ', at), text.size());
        if (!lines.back().empty() && lines.back().size() + 1 + end - at > LINE) {
            lines.emplace_back();
        }
        lines.back() += (lines.back().empty() ? u"" : u" ") + text.substr(at, end - at);
        at = end + 1;
    }
    return lines;
}

}  // namespace

bool IsKind(const BTLUNIT* unit, const char* kind) {
    return kind != nullptr && unit != nullptr && unit->m_FixData != nullptr && data::g_UnitFixDataTable.Find(kind) == unit->m_FixData;
}

const PortEnemyVariant* GetVersion(const BTLUNIT* unit) {
    const Trait* const trait = FindTrait(unit);
    return trait != nullptr ? trait->version.get() : nullptr;
}

s32 ChangeHp(const BTLUNIT* unit, s32 hp) {
    if (hp <= 0) {
        return hp;
    }
    AskMods(unit);
    if (const Trait* trait = FindTrait(unit)) {
        hp = std::max(1, (hp * trait->hpPercent + 50) / 100 + trait->hpAdded);
    }
    if (IsHard() && IsBoss(unit)) {
        hp = (hp * 130 + 50) / 100;
    }
    return hp;
}

s32 ChangeDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage) { return ChangeBossDamage(attacker, target, damage); }

}  // namespace remix
}  // namespace pce

void pce_UnitEntered(pce::remix::BTLUNIT* unit) {
    using namespace pce::remix;
    if (IsEnemy(unit) && FindTrait(unit) != nullptr) {
        s_Entered.push_back(unit->m_Id);
    }
}

wld::btl::data::WEAPON* pce_ChangeWeapon(const pce::remix::BTLUNIT* attacker, const pce::remix::BTLUNIT* target, wld::btl::data::WEAPON* weapon) {
    using namespace pce::remix;
    if (weapon == nullptr || weapon->m_DamageFunction == nullptr || target == nullptr || !IsEnemy(attacker) ||
        target->m_Belong != wld::btl::unit::BTL_BELONG_PLAYER) {
        return weapon;
    }
    const Trait* trait = FindTrait(attacker);
    bool isPiercing = trait != nullptr && trait->isPiercing;
    const TraitStatus* bossHit = GetBossHit(attacker, &isPiercing);
    if (trait == nullptr && bossHit == nullptr && !isPiercing) {
        return weapon;
    }
    static WEAPON s_Weapon;
    s_Weapon = *weapon;
    if (trait != nullptr) {
        for (const TraitStatus& status : trait->hits) {
            AddHit(&s_Weapon, status);
        }
        if (trait->element >= 0) {
            s_Weapon.m_Element = static_cast<u32>(trait->element);
        }
        if (trait->attackAdded != 0 && strcmp(weapon->m_DamageFunction, "weaponGetPowerDefault") == 0 && weapon->m_RawPower[0] > 0) {
            s_Weapon.m_RawPower[0] = std::max<s64>(1, weapon->m_RawPower[0] + trait->attackAdded);
        }
    }
    if (bossHit != nullptr) {
        AddHit(&s_Weapon, *bossHit);
    }
    if (isPiercing) {
        s_Weapon.m_SpecialFlags |= wld::btl::data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
    }
    return &s_Weapon;
}

const char* pce_ChangeTattle(const pce::remix::BTLUNIT* unit, const char* label) {
    using namespace pce;
    using namespace pce::remix;
    const Trait* trait = portRemix2Notes() != 0 ? FindTrait(unit) : nullptr;
    const u16* game = trait != nullptr && trait->version == nullptr && label != nullptr && msg::g_Manager != nullptr ? msg::g_Manager->getText(label) : nullptr;
    if (game == nullptr) {
        return label;
    }
    // The text may hold zeros inside its tags, so its length comes from the game and not from the first zero.
    std::u16string text(msg::AsChar16(game), static_cast<size_t>(msg::g_Manager->getTextSize(label)) / sizeof(u16));
    while (!text.empty() && text.back() == u'\0') {
        text.pop_back();
    }
    // Two lines to a page, each page after one of the game's own page breaks.
    const std::u16string words = Describe(*trait);
    if (words.empty()) {
        return label;
    }
    const std::vector<std::u16string> sentences = Wrap(words);
    for (size_t i = 0; i < sentences.size(); i++) {
        if (i % 2 == 0) {
            for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_SYSTEM, msg::TAG_PAGE_BREAK, static_cast<u16>(0)}) {
                text.push_back(static_cast<char16_t>(part));
            }
        } else {
            text += u"\n";
        }
        text += sentences[i];
    }
    features::SetText("REMIX_TATTLE", text);
    return "REMIX_TATTLE";
}
