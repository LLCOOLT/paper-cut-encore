// Remix: the enemies of the field lead to other groups of enemies than in the game. Which ones is Paper Cut's: its settings,
// sets and seed (port/remix2.h, port/master_quest.h; paper_cut/fights_master_quest.cpp puts the set in play into this game's
// names). With several lines for the same area and lead, the seed, the room and the enemy choose one, always the same.
// Only the group changes: the stage, the audience and the prizes stay those of the room. Fights with a rule or a scene of
// their own (bosses above all) and the Glitz Pit's teams stay as they are.
#include "remix.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "code_mods/lua_host.h"
#include "adventure_core/core.h"
#include "encore/adventure.h"
#include "fs/elf_file.h"
#include "paper_cut/fights_master_quest.h"
#include "paper_cut/world_slot_fights.h"
#include "port/remix2.h"
#include "pouch/pouch.h"
#include "sets.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace remix {
namespace {

using wld::btl::data::BattleGroupData;
using wld::btl::data::ENTRYUNIT;

struct Kind {
    const char* name;  // in a set
    const char* kind;  // the unit's name in the game's battle data
};
const Kind KINDS[] = {
    {"GOOMBA", "クリボー"},
    {"PARAGOOMBA", "パタクリボー"},
    {"SPIKY_GOOMBA", "トゲクリボー"},
    {"HYPER_GOOMBA", "ハイパークリボー"},
    {"HYPER_PARAGOOMBA", "ハイパーパタクリボー"},
    {"HYPER_SPIKY_GOOMBA", "ハイパートゲクリボー"},
    {"GLOOMBA", "ヤミクリボー"},
    {"PARAGLOOMBA", "ヤミパタクリボー"},
    {"SPIKY_GLOOMBA", "ヤミトゲクリボー"},
    {"SPINIA", "ヒンニャー"},
    {"SPANIA", "ハンニャー"},
    {"SPUNIA", "ヘンニャー"},
    {"MAGIKOOPA", "カメック"},
    {"RED_MAGIKOOPA", "赤カメック"},
    {"WHITE_MAGIKOOPA", "白カメック"},
    {"GREEN_MAGIKOOPA", "緑カメック"},
    {"KOOPATROL", "トゲノコ"},
    {"DARK_KOOPATROL", "トゲノコエース"},
    {"HAMMER_BRO", "ハンマーブロス"},
    {"FIRE_BRO", "ファイアブロス"},
    {"BOOMERANG_BRO", "ブーメランブロス"},
    {"KOOPA_TROOPA", "ノコノコ"},
    {"PARATROOPA", "パタパタ"},
    {"DARK_KOOPA", "ヤミノコ"},
    {"DARK_PARATROOPA", "ヤミパタ"},
    {"SHADY_KOOPA", "ウラノコ"},
    {"SHADY_PARATROOPA", "ウラパタ"},
    {"BALD_CLEFT", "シンノスケ"},
    {"HYPER_BALD_CLEFT", "ハイパーシンノスケ"},
    {"CLEFT", "モノクロシンエモン"},
    {"HYPER_CLEFT", "ハイパーシンエモン"},
    {"MOON_CLEFT", "シンエモン"},
    {"FUZZY", "チョロボン"},
    {"GREEN_FUZZY", "グリーンチョロボン"},
    {"FLOWER_FUZZY", "フラワーチョロボン"},
    {"DULL_BONES", "ホネノコ"},
    {"RED_BONES", "赤ホネノコ"},
    {"DRY_BONES", "カロン"},
    {"DARK_BONES", "黒カロン"},
    {"DARK_PUFF", "モノクロクロクモーン"},
    {"RUFF_PUFF", "クロクモーン"},
    {"ICE_PUFF", "ブリザード"},
    {"POISON_PUFF", "ドクガッスン"},
    {"PALE_PIRANHA", "モノクロパックン"},
    {"PIRANHA_PLANT", "パックンフラワー"},
    {"FROST_PIRANHA", "アイスパックン"},
    {"PUTRID_PIRANHA", "ポイズンパックン"},
    {"X_NAUT", "軍団ザコ"},
    {"ELITE_X_NAUT", "軍団ザコエリート"},
    {"X_NAUT_PHD", "軍団ザコ魔法使い"},
    {"YUX", "バリアーン"},
    {"Z_YUX", "バリアーンZ"},
    {"X_YUX", "バリアーンカスタム"},
    {"PIDER", "パイダース"},
    {"ARANTULA", "チュランタラー"},
    {"CRAZEE_DAYZEE", "パンジーさん"},
    {"AMAZY_DAYZEE", "きらめくパンジーさん"},
    {"BUZZY_BEETLE", "メット"},
    {"SPIKE_TOP", "トゲメット"},
    {"PARABUZZY", "パタメット"},
    {"SPIKY_PARABUZZY", "パタトゲメット"},
    {"RED_SPIKY_BUZZY", "クリムゾントゲメット"},
    {"BOO", "テレサ"},
    {"DARK_BOO", "パープルテレサ"},
    {"SWOOPER", "バサバサ"},
    {"SWOOPULA", "バサバサチュルル"},
    {"SWAMPIRE", "バサバサグリーン"},
    {"EMBER", "エルモス"},
    {"LAVA_BUBBLE", "バブル"},
    {"PHANTOM_EMBER", "ファントム"},
    {"BULLET_BILL", "キラー"},
    {"BILL_BLASTER", "キラー大砲"},
    {"BOMBSHELL_BILL", "スーパーキラー"},
    {"BOMBSHELL_BILL_BLASTER", "スーパーキラー大砲"},
    {"BULKY_BOB_OMB", "ヘビーボム"},
    {"BOB_OMB", "ボムへい"},
    {"BOB_ULK", "ジャイアントボム"},
    {"POKEY", "サンボ"},
    {"POISON_POKEY", "サンボマミー"},
    {"WIZZERD", "マホーン"},
    {"DARK_WIZZERD", "スーパーマホーン"},
    {"ELITE_WIZZERD", "マホーンカスタム"},
    {"CHAIN_CHOMP", "ワンワン"},
    {"RED_CHOMP", "バーストワンワン"},
    {"BANDIT", "ボロドー"},
    {"BIG_BANDIT", "ボロドーキング"},
    {"BADGE_BANDIT", "バッジボロドー"},
    {"DARK_CRAW", "ダークキーパー"},
    {"LAKITU", "ジュゲム"},
    {"DARK_LAKITU", "ハイパージュゲム"},
    {"SPINY", "トゲゾー"},
    {"BRISTLE", "トゲダルマー"},
    {"DARK_BRISTLE", "ヤミトゲダルマ"},
    {"SKY_BLUE_SPINY", "ハイパートゲゾー"},
    // The Glitz Pit's own fighters, for the traits only: its teams stay as they are.
    {"GOOMBA_GLITZVILLE", "クリクリ３兄弟"},
    {"KP_KOOPA", "ノコノコファイター"},
    {"KP_PARATROOPA", "パタパタファイター"},
    {"IRON_CLEFT_RED", "アイアンシンエモン"},
    {"IRON_CLEFT_GREEN", "アイアンシンエモン２"},
};

/** Where the units of a group stand, by their number: as the game's own groups do. */
struct Place {
    f32 x, z;
};
const s32 UNITS_MAX = 5;
const Place PLACES[UNITS_MAX][UNITS_MAX] = {
    {{90.0f, 0.0f}},
    {{70.0f, 0.0f}, {110.0f, 10.0f}},
    {{50.0f, -10.0f}, {90.0f, 0.0f}, {130.0f, 10.0f}},
    {{30.0f, -10.0f}, {70.0f, 0.0f}, {110.0f, 10.0f}, {150.0f, 20.0f}},
    {{10.0f, -20.0f}, {50.0f, -10.0f}, {90.0f, 0.0f}, {130.0f, 10.0f}, {170.0f, 20.0f}},
};

}  // namespace

const char* FindKind(const std::string& name) {
    const Kind* found = std::find_if(std::begin(KINDS), std::end(KINDS), [&](const Kind& kind) { return name == kind.name; });
    return found != std::end(KINDS) ? found->kind : nullptr;
}

const std::vector<Trait>& GetTraits() { return fights::GetBattleSet().traits; }

const ENTRYUNIT* FindUnit(const char* kind) {
    wld::res::ResElf* elf = wld::btl::data::g_DisposRes.get() != nullptr ? wld::btl::data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    fs::ElfFile* file = elf != nullptr ? elf->m_File : nullptr;
    const BattleGroupData* group =
        file != nullptr ? static_cast<const BattleGroupData*>(file->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    for (; group != nullptr && group->name != nullptr; group++) {
        const ENTRYUNIT* units = reinterpret_cast<const ENTRYUNIT*>(group->units);
        for (s32 i = 0; i < group->unitNum; i++) {
            if (strcmp(units[i].m_Name, kind) == 0) {
                return &units[i];
            }
        }
    }
    return nullptr;
}

namespace {

/** A group made by the remix. The enemy points to it for as long as it is in the room, so it is kept. */
struct Made {
    BattleGroupData group;
    ENTRYUNIT units[UNITS_MAX];
};

/** Fills in the units of the group. False: the area doesn't have them all. */
bool Make(const fights::SetFight& fight, const BattleGroupData& group, Made* made) {
    const s32 count = static_cast<s32>(fight.kinds.size());
    for (s32 i = 0; i < count; i++) {
        const ENTRYUNIT* unit = FindUnit(fight.kinds[static_cast<size_t>(i)]);
        if (unit == nullptr) {
            return false;
        }
        made->units[i] = *unit;
        made->units[i].m_Position.set_x(PLACES[count - 1][i].x);
        made->units[i].m_Position.set_z(PLACES[count - 1][i].z);
    }
    made->group = group;
    made->group.unitNum = count;
    made->group.units = reinterpret_cast<const BattleGroupData::Unit*>(made->units);
    return true;
}

}  // namespace

bool IsMasterQuest() { return portRemix2Fights() >= PORT_RX_FIGHTS_MASTER; }

u32 GetSeed() { return portRemix2Seed(); }

u32 Hash(u32 number, const char* text) {
    u32 hash = 2166136261u;
    for (s32 i = 0; i < 4; i++) {
        hash = (hash ^ ((number >> (8 * i)) & 0xff)) * 16777619u;
    }
    for (; *text != '\0'; text++) {
        hash = (hash ^ static_cast<u8>(*text)) * 16777619u;
    }
    return hash ^ (hash >> 15);
}

}  // namespace remix
}  // namespace pce

namespace pce {
namespace remix {
namespace {

const BattleGroupData* Draw(const char* enemy, const BattleGroupData* group) {
    if (const wld::btl::data::BattleGroupData* const drawn = pce::paper_cut::ChangeSlotFight(group)) {
        return drawn;
    }
    // Ordinary fights only; the Glitz Pit's teams stay as they were booked.
    if (group == nullptr || group->name == nullptr || (group->flags & ~wld::fld::npc::NPC_ENCOUNT_NO_FIRST_STRIKE_SKIP) != 0 ||
        group->unitNum <= 0 || strncmp(group->name, "tou", 3) == 0 || pouch::g_PouchData == nullptr || !pce::adventure::IsOwnFile()) {
        return group;
    }
    std::vector<const pce::fights::SetFight*> fights;
    for (const pce::fights::SetFight& fight : pce::fights::GetBattleSet().fights) {
        if (strncmp(group->name, fight.area.c_str(), 3) == 0 && strcmp(group->units[0].kindName, fight.lead) == 0) {
            fights.push_back(&fight);
        }
    }
    const std::string key = std::string(pouch::g_PouchData->mapName.c_str()) + " " + (enemy != nullptr ? enemy : "") + " " + group->name;
    static std::map<std::string, Made> s_Made;
    for (u32 number = Hash(GetSeed(), key.c_str()); !fights.empty(); number = Hash(number, "next")) {
        const size_t place = number % fights.size();
        Made made;
        if (Make(*fights[place], *group, &made)) {
            Made& kept = s_Made[key];
            kept = made;
            kept.group.units = reinterpret_cast<const BattleGroupData::Unit*>(kept.units);
            fprintf(stderr, "[adventure] remix: %s in %s has %d enemies\n", group->name, pouch::g_PouchData->mapName.c_str(), kept.group.unitNum);
            return &kept.group;
        }
        fights.erase(fights.begin() + static_cast<ptrdiff_t>(place));
    }
    return group;
}

/** The mods in Lua have the last word on an ordinary fight. */
const BattleGroupData* AskMods(const char* enemy, const BattleGroupData* group) {
    if (group == nullptr || group->name == nullptr || (group->flags & ~wld::fld::npc::NPC_ENCOUNT_NO_FIRST_STRIKE_SKIP) != 0 ||
        group->unitNum <= 0 || group->unitNum > UNITS_MAX || strncmp(group->name, "tou", 3) == 0 || pouch::g_PouchData == nullptr ||
        !code_mods::lua::IsHeard("formation")) {
        return group;
    }
    std::vector<std::string> units;
    for (s32 i = 0; i < group->unitNum; i++) {
        units.push_back(group->units[i].kindName);
    }
    const std::string room = pouch::g_PouchData->mapName.c_str();
    if (!code_mods::lua::AskFormation(room.substr(0, 3), room, &units)) {
        return group;
    }
    // One that no fight of the area has is left out: its data isn't loaded here.
    fights::SetFight fight;
    for (const std::string& unit : units) {
        if (const ENTRYUNIT* const known = FindUnit(unit.c_str())) {
            fight.kinds.push_back(known->m_Name);
        } else {
            fprintf(stderr, "[lua] formation: no fight of %s has %s\n", room.c_str(), unit.c_str());
        }
    }
    static std::map<std::string, Made> s_ByMods;
    Made made;
    if (fight.kinds.empty() || !Make(fight, *group, &made)) {
        return group;
    }
    Made& kept = s_ByMods[room + " " + (enemy != nullptr ? enemy : "") + " " + group->name];
    kept = made;
    kept.group.units = reinterpret_cast<const BattleGroupData::Unit*>(kept.units);
    return &kept.group;
}

}  // namespace
}  // namespace remix
}  // namespace pce

const wld::btl::data::BattleGroupData* pce_ChangeBattleGroup(const char* enemy, const wld::btl::data::BattleGroupData* group) {
    return pce::remix::AskMods(enemy, pce::remix::Draw(enemy, group));
}
