// The wanted posters: after each chapter a Toad in Rogueport puts up a new one. A tough enemy with a colour of its own waits
// in a room of a chapter that is over, once Mario has read its poster, and the Toad pays for beating it. It walks, looks for
// Mario and is struck first like any enemy of the game; its battle is one of the game's own with that kind, but it is alone in
// it. Its numbers, look, name and borrowed move are a changed enemy's (enemy_maker/enemy_maker.h), as in Paper Cut
// (port/src/aurora/wanted_posters_aurora.c).
#include <stdio.h>
#include <string.h>

#include <string>

#include "achievements/achievements.h"
#include "encore/features.h"
#include "encore/side_jobs.h"
#include "enemy_maker/enemy_maker.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "fs/elf_file.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "pages/pages.h"
#include "places.h"
#include "port/discover.h"
#include "port/enemy_variant.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "snd/fnd/crc32.h"
#include "story_extras/people.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace side_jobs {
/**
 * A battle that begins by walking into an enemy: those are named after their room and their number in it, as "win_02_12_off_1"
 * or "mri_12_01". The story's have names of their own, but for the first one in the Great Tree.
 */
bool IsFieldBattle(const char* name) {
    int room = 0, number = 0;
    return sscanf(name, "%*3[a-z]_%2d_%2d", &room, &number) == 2 && strcmp(name, "mri_01_01") != 0;
}

namespace {

using modes::FormatLabel;
using modes::GetText;

struct Poster {
    const char* map;
    const char* from;
    const char* to;
    f32 part;
    const char* look;  // the game's name for the character on the map
    const char* kind;  // and in a battle
    s32 moreHp, moreAttack, defence;
    u32 color;
    f32 size;
    s32 move;  // PORT_VARIANT_MOVE_*
    s32 coins;
    const char* prize;
};
// One for each chapter. "SIDE_JOBS_POSTER_" and its number is the label of its name.
const Poster POSTERS[CHAPTER_COUNT] = {
    {"hei_03", "w_bero", "e_bero", 0.5f, "クリボー", "KURIBOO", 13, 2, 1, 0xc0703c, 1.5f, PORT_VARIANT_MOVE_NONE, 40, "ITEM_USE_GOLD_INGOT"},
    {"win_00", "w_bero", "e_bero", 0.5f, "モノクロクロクモーン", "MONOCHROME_KUROKUMORN", 17, 2, 0, 0x7050c8, 1.6f, PORT_VARIANT_MOVE_ELECTRIC, 60, "ITEM_USE_KAMINARI_GOROGORO"},
    {"mri_11", "w_bero", "e_bero", 0.5f, "パックンフラワー（灰）", "MONOCHROME_PAKKUN", 20, 3, 0, 0x98c0ff, 1.6f, PORT_VARIANT_MOVE_FREEZE, 80, "ITEM_USE_DEKADEKA_DRINK"},
    {"gra_00", "e_bero", "w_bero", 0.5f, "ハイパークリボー", "HYPER_KURIBOO", 24, 3, 1, 0x5060e0, 1.7f, PORT_VARIANT_MOVE_DIZZY, 100, "ITEM_USE_KATIKATI_KOURA"},
    {"muj_03", "e_bero", "w_bero", 0.6f, "ポイズンパックン", "POISON_PAKKUN", 27, 3, 1, 0x88c040, 1.7f, PORT_VARIANT_MOVE_POISON, 120, "ITEM_USE_ROYAL_JELLY"},
    {"dou_00", "e_bero", "w_bero", 0.5f, "パタメット", "PATAMET", 30, 3, 0, 0xe03028, 1.6f, PORT_VARIANT_MOVE_BURN, 150, "ITEM_USE_KIRAKIRA_OTOSHI"},
    {"muj_05", "e_bero", "w_bero", 0.5f, "フラワーチョロボン", "FLOWER_CHOROBON", 34, 3, 1, 0xf0a0d0, 1.7f, PORT_VARIANT_MOVE_SLEEP, 180, "ITEM_USE_ULTRA_KINOKO"},
    {"las_01", "w_bero", "e_bero", 0.5f, "バサバサチュルル", "BASABASA_CHURURU", 44, 4, 1, 0x403058, 1.7f, PORT_VARIANT_MOVE_CONFUSE, 250, "ITEM_USE_KINKYUU_KINOKO"},
};

// Ours, in the save: the enemy is beaten, and the Toad has paid.
std::string GetFlag(const char* what, int poster) { return std::string("GSWF_PCE_WANTED_") + what + "_" + std::to_string(poster + 1); }
bool Is(const char* what, int poster) { return pouch::g_Switch->getGswf(GetFlag(what, poster).c_str()); }

std::string GetName(int poster) { return GetText("SIDE_JOBS_POSTER_" + std::to_string(poster + 1)); }
std::string GetPlace(int poster) { return GetPlaceName(POSTERS[poster].map); }

bool IsOn() { return pce_GetOption("side_jobs.posters") != 0; }

/** The next poster to be read: of any chapter that is over, as an open world has them in its own order; or -1. */
int GetNext() {
    for (int i = 0; i < CHAPTER_COUNT; i++) {
        if (!Is("PAID", i) && people::IsStoryAt(CHAPTER_ENDS[i])) {
            return i;
        }
    }
    return -1;
}

/** The poster that was read and isn't paid yet, or -1. (A bounty beaten in an older version counts as read.) */
int GetHunted() {
    for (int i = 0; i < CHAPTER_COUNT; i++) {
        if (!Is("PAID", i) && (Is("READ", i) || Is("BEATEN", i))) {
            return i;
        }
    }
    return -1;
}

int CountPaid() {
    int count = 0;
    for (int i = 0; i < CHAPTER_COUNT; i++) {
        count += Is("PAID", i) ? 1 : 0;
    }
    return count;
}

// ---- The battle ----

constexpr const char* NAMES[CHAPTER_COUNT] = {"people_wanted_1", "people_wanted_2", "people_wanted_3", "people_wanted_4",
                                              "people_wanted_5", "people_wanted_6", "people_wanted_7", "people_wanted_8"};
int s_Fought = -1;  // the poster whose battle is on
s32 s_Result = 0;

const char* GetBasicParam(const char* unit) {
    if (unit == nullptr || wld::btl::data::g_UnitFixDataTable.m_Sorted == nullptr) {
        return "";
    }
    auto* found = wld::btl::data::g_UnitFixDataTable.SearchHash(unit, snd::fnd::CalcCrc32(unit, 0));
    return found != nullptr ? (*found)->m_Data->m_BasicParam : "";
}

/** The game's smallest battle of this map's area with the kind in it, among those that begin by walking into an enemy. */
std::string FindBattle(const std::string& kind) {
    const auto* file = wld::btl::data::g_DisposRes.getAs<wld::res::ResElf>();
    const auto* group = file != nullptr ? static_cast<const wld::btl::data::BattleGroupData*>(file->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    const std::string wanted = "ENEMY_" + kind + "_BASIC_PARAM";
    std::string best;
    s32 fewest = 100;
    for (; group != nullptr && group->name != nullptr; group++) {
        if (!IsFieldBattle(group->name) || group->unitNum >= fewest) {
            continue;
        }
        for (s32 i = 0; i < group->unitNum; i++) {
            if (wanted == GetBasicParam(group->units[i].kindName)) {
                best = group->name;
                fewest = group->unitNum;
            }
        }
    }
    return best;
}

/** The battle without anybody but the wanted enemy, to a mini-boss's music. The game's own stays as it is. */
const wld::btl::data::BattleGroupData* MakeBattle(int poster) {
    static wld::btl::data::BattleGroupData s_Group;
    static wld::btl::data::BattleGroupData::Unit s_Unit;
    const auto* file = wld::btl::data::g_DisposRes.getAs<wld::res::ResElf>();
    const auto* group = file != nullptr ? static_cast<const wld::btl::data::BattleGroupData*>(file->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    const std::string name = FindBattle(POSTERS[poster].kind), wanted = std::string("ENEMY_") + POSTERS[poster].kind + "_BASIC_PARAM";
    for (; group != nullptr && group->name != nullptr; group++) {
        if (name != group->name) {
            continue;
        }
        for (s32 i = 0; i < group->unitNum; i++) {
            if (wanted == GetBasicParam(group->units[i].kindName)) {
                s_Group = *group;
                s_Unit = group->units[i];
                s_Group.units = &s_Unit;
                s_Group.unitNum = 1;
                s_Group.bgm = "BGM_BTL_SmallBoss";
                return &s_Group;
            }
        }
    }
    return nullptr;
}

/** The enemy is on the map: he gets his battle. */
void Prepare(int poster, wld::fld::npc::Npc* npc) {
    const auto* const battle = MakeBattle(poster);
    if (battle == nullptr) {
        fprintf(stderr, "[wanted] no battle here has the kind %s\n", POSTERS[poster].kind);
        npc->changeState(wld::fld::npc::NPC_STATE_ZOMBIE, true);
        return;
    }
    npc->setBattleGroup(battle);
    npc->m_BattleSetData.m_Flags |= wld::btl::BATTLESET_FLAG_LOSS_ALLOWED;
    fprintf(stderr, "[wanted] %d is in %s, battle %s\n", poster + 1, POSTERS[poster].map, battle->name);
    tools::Notify(modes::MakePages(FormatLabel("SIDE_JOBS_IN_AREA", {GetName(poster)})));
}

/** The battle that begins is the wanted enemy's: he comes changed. */
void Arm(int poster) {
    const Poster& bounty = POSTERS[poster];
    PortEnemyVariant foe;
    portEnemyVariantInit(&foe, enemy_maker::FindKind(bounty.kind));
    foe.hpAdd = bounty.moreHp;
    foe.attack = bounty.moreAttack;
    foe.defense = bounty.defence;
    foe.color = bounty.color << 8 | 0xff;
    foe.sizePercent = static_cast<int>(bounty.size * 100.0f + 0.5f);
    foe.move = bounty.move;
    snprintf(foe.name, sizeof(foe.name), "%s", GetName(poster).c_str());
    snprintf(foe.tattle, sizeof(foe.tattle), "%s",
             FormatLabel("SIDE_JOBS_TATTLE", {GetName(poster), modes::GetEnemyName(bounty.kind), std::to_string(bounty.moreHp),
                                              std::to_string(bounty.moreAttack)}).c_str());
    enemy_maker::Arm(&foe, 1);
    fprintf(stderr, "[wanted] the battle of %d begins\n", poster + 1);
}

void EndBattle() {
    const int poster = s_Fought;
    s_Fought = -1;
    enemy_maker::Arm(nullptr, 0);
    fprintf(stderr, "[wanted] the battle of %d is over: %d\n", poster + 1, s_Result);
    if (s_Result == wld::btl::BATTLERESULT_WIN) {
        pouch::g_Switch->setGswf(GetFlag("BEATEN", poster).c_str(), true);
        tools::Notify(modes::MakePages(FormatLabel("SIDE_JOBS_HUNT_WON", {GetName(poster)})));
    }
}

features::EachFrame s_Update([] {
    if (!features::IsInGame() || wld::fld::g_Manager == nullptr) {
        if (s_Fought >= 0) {
            s_Fought = -1;  // back to the title in the middle of it
            enemy_maker::Arm(nullptr, 0);
        }
        return;
    }
    const auto* const work = wld::btl::g_BattleWork;
    if (wld::fld::g_Manager->isBattle()) {
        const auto* const info = work != nullptr ? work->m_FieldBattleInfo : nullptr;
        if (s_Fought < 0 && info != nullptr && wld::fld::g_Manager->m_NpcManager != nullptr) {
            const int poster = GetHunted();
            const auto* const npc = poster >= 0 ? wld::fld::g_Manager->m_NpcManager->find(NAMES[poster]) : nullptr;
            if (npc != nullptr && info->m_SetData == &npc->m_BattleSetData) {
                s_Fought = poster;
                s_Result = 0;
                Arm(poster);
            }
        } else if (s_Fought >= 0 && info != nullptr) {
            s_Result = info->m_Result;
        }
    } else if (s_Fought >= 0) {
        EndBattle();
    }
});

// ---- The enemy on the map ----

template <int NUMBER>
struct Enemy {
    static bool IsWanted() { return IsOn() && GetHunted() == NUMBER && !Is("BEATEN", NUMBER); }
    static void Talk() {}
    static bool Find(f32* x, f32* y, f32* z) {
        const Poster& poster = POSTERS[NUMBER];
        return FindPlace(poster.from, poster.to, poster.part, x, y, z);
    }
    static void Ready(wld::fld::npc::Npc* npc) { Prepare(NUMBER, npc); }
    people::Register person{{NAMES[NUMBER], POSTERS[NUMBER].look, POSTERS[NUMBER].map, 0.0f, 0.0f, 0.0f, 270.0f, IsWanted, Talk,
                             POSTERS[NUMBER].size, false, POSTERS[NUMBER].color, Find, 0.0f, Ready}};
};
const Enemy<0> s_Enemy0;
const Enemy<1> s_Enemy1;
const Enemy<2> s_Enemy2;
const Enemy<3> s_Enemy3;
const Enemy<4> s_Enemy4;
const Enemy<5> s_Enemy5;
const Enemy<6> s_Enemy6;
const Enemy<7> s_Enemy7;

// ---- The Toad ----

void Pay(int poster) {
    const Poster& bounty = POSTERS[poster];
    const std::string prize = modes::GetItemName(bounty.prize);
    people::AddCoins(bounty.coins);
    pouch::g_Switch->setGswf(GetFlag("PAID", poster).c_str(), true);
    achievements::Count("wanted_bounties");
    portDiscoverUsed("wanted_posters");
    std::string after;
    if (pouch::g_PouchData->getEmptyHaveItemCount() > 0) {
        people::HandOver(bounty.prize);
    } else {
        const auto* const data = wld::fld::item::GetData(bounty.prize);
        const s32 coins = data != nullptr && data->price > 1 ? data->price / 2 : 20;
        people::AddCoins(coins);
        after = FormatLabel("SIDE_JOBS_PAY_NO_ROOM", {prize, std::to_string(coins)}) + "\n";
    }
    if (CountPaid() == CHAPTER_COUNT) {
        after += GetText("SIDE_JOBS_ALL_PAID");
    } else {
        after += FormatLabel("SIDE_JOBS_PAID_COUNT", {std::to_string(CountPaid()), std::to_string(CHAPTER_COUNT)});
        if (GetNext() >= 0) {
            after += " " + GetText("SIDE_JOBS_NEXT_POSTER");
        }
    }
    pages::OpenText(modes::MakePages(FormatLabel("SIDE_JOBS_PAID", {GetName(poster), std::to_string(bounty.coins), prize})));
    people::SayAfter(after);
}

void TalkToad() {
    const int hunted = GetHunted(), next = GetNext();
    if (hunted >= 0 && Is("BEATEN", hunted)) {
        Pay(hunted);
        return;
    }
    if (hunted < 0 && next < 0) {
        const char* label = CountPaid() == CHAPTER_COUNT ? "SIDE_JOBS_ALL_PAID" : CountPaid() > 0 ? "SIDE_JOBS_NO_POSTER" : "SIDE_JOBS_FIRST_LATER";
        pages::OpenText(modes::MakePages(GetText(label)));
        return;
    }
    const int poster = hunted >= 0 ? hunted : next;
    const Poster& bounty = POSTERS[poster];
    pages::OpenText(modes::MakePages(FormatLabel(hunted >= 0 ? "SIDE_JOBS_STILL_WANTED" : "SIDE_JOBS_WANTED",
                                                 {GetName(poster), modes::GetEnemyName(bounty.kind), GetPlace(poster),
                                                  std::to_string(bounty.coins), modes::GetItemName(bounty.prize)})));
    pouch::g_Switch->setGswf(GetFlag("READ", poster).c_str(), true);
}
// On the right of the plaza, where the way to the east begins.
const people::Register s_Toad({"people_wanted_toad", "キノピオ", "gor_01", 35.0f, 0.0f, -26.0f, 270.0f, IsOn, TalkToad});

}  // namespace
}  // namespace side_jobs
}  // namespace pce

s32 pce_ChangeWantedDamage(const wld::btl::unit::BTLUNIT*, s32 damage) { return damage; }  // (enemy_maker adds it)
