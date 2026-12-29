// Professor Frankly's field studies: after the story he arranges fights with the foes that the Tattle Log still lacks.
#include <set>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "fs/elf_file.h"
#include "pages/pages.h"
#include "people.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "port/achievements.h"
#include "port/discover.h"
#include "side_jobs/places.h"
#include "snd/fnd/crc32.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;

const char THESIS[] = "GSWF_PCE_THESIS";  // ours, in the save: the badge was given
const char REWARD[] = "ITEM_BADGE_HP_MIERU";  // Peekaboo

// Where foes stand about, in the order of the story. The battles of each have a file of their own.
const char* const AREAS[] = {"gor", "tik", "hei", "gon", "win", "mri", "tou", "gra", "jin", "muj", "dou", "rsh", "eki", "pik", "bom", "moo", "aji", "las", "jon"};

/** One ordinary battle of the game and the kinds of foes in it ("KURIBOO"). */
struct Battle {
    std::string name;
    std::vector<std::string> kinds;
};

/** The kind a unit of a battle has in the Tattle Log, from the name of its numbers: "ENEMY_KURIBOO_BASIC_PARAM". */
std::string GetKind(const char* unit) {
    if (unit == nullptr || wld::btl::data::g_UnitFixDataTable.m_Sorted == nullptr) {
        return "";
    }
    auto* found = wld::btl::data::g_UnitFixDataTable.SearchHash(unit, snd::fnd::CalcCrc32(unit, 0));
    if (found == nullptr) {
        return "";
    }
    const std::string param = (*found)->m_Data->m_BasicParam;
    const std::string before = "ENEMY_", after = "_BASIC_PARAM";
    if (param.size() <= before.size() + after.size() || param.compare(0, before.size(), before) != 0) {
        return "";
    }
    return param.substr(before.size(), param.size() - before.size() - after.size());
}

/** Every battle that begins by walking into a foe. They are read once, which takes a moment. */
const std::vector<Battle>& GetBattles() {
    static std::vector<Battle> s_Battles;
    if (!s_Battles.empty()) {
        return s_Battles;
    }
    for (const char* area : AREAS) {
        wld::btl::data::LoadMapDispos(area);
        const auto* file = wld::btl::data::g_DisposRes.getAs<wld::res::ResElf>();
        const auto* group = file != nullptr ? static_cast<const wld::btl::data::BattleGroupData*>(file->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
        for (; group != nullptr && group->name != nullptr; group++) {
            // The others are bosses and events.
            if (!side_jobs::IsFieldBattle(group->name)) {
                continue;
            }
            Battle battle;
            battle.name = group->name;
            for (s32 i = 0; i < group->unitNum; i++) {
                const std::string kind = GetKind(group->units[i].kindName);
                if (!kind.empty()) {
                    battle.kinds.push_back(kind);
                }
            }
            s_Battles.push_back(battle);
        }
    }
    const std::string map = pouch::g_PouchData->mapName;
    wld::btl::data::LoadMapDispos(map.substr(0, map.find('_')).c_str());
    return s_Battles;
}

std::string GetFlag(const std::string& kind) { return "GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_" + kind; }

/** The kinds that the Tattle Log has a page for and that are not in it yet. */
std::set<std::string> GetMissing() {
    std::set<std::string> kinds;
    const wld::res::ResElf* data = wld::btl::data::g_EnemyDataRes.getAs<wld::res::ResElf>();
    if (data == nullptr) {
        return kinds;
    }
    const auto* enemies = static_cast<const ui::hud::MonosiriData*>(data->getSymbol("wld::btl::data::s_Data"));
    const s32 number = *static_cast<const s32*>(data->getSymbol("wld::btl::data::s_DataNum"));
    for (s32 i = 0; i < number; i++) {
        if (enemies[i].logText != nullptr && !pouch::g_Switch->getGswf(GetFlag(enemies[i].kind).c_str())) {
            kinds.insert(enemies[i].kind);
        }
    }
    return kinds;
}

/** What there is to study: the next battle, and how many missing kinds the battles have between them. */
struct Study {
    const Battle* battle = nullptr;
    s32 count = 0;   // kinds that a study can show
    s32 others = 0;  // kinds that only have fights of their own
};
Study FindStudy() {
    const std::set<std::string> missing = GetMissing();
    std::set<std::string> found;
    Study study;
    for (const Battle& battle : GetBattles()) {
        for (const std::string& kind : battle.kinds) {
            if (missing.count(kind) != 0) {
                study.battle = study.battle == nullptr ? &battle : study.battle;
                found.insert(kind);
            }
        }
    }
    study.count = static_cast<s32>(found.size());
    study.others = static_cast<s32>(missing.size() - found.size());
    return study;
}

void EndStudy(const Battle& battle, bool isWon) {
    if (!isWon) {
        pages::OpenText(GetText("STORY_EXTRAS_STUDY_LOST"));
        return;
    }
    const std::set<std::string> missing = GetMissing();
    s32 count = 0;
    std::set<std::string> kinds(battle.kinds.begin(), battle.kinds.end());
    for (const std::string& kind : kinds) {
        if (missing.count(kind) != 0) {
            pouch::g_Switch->setGswf(GetFlag(kind).c_str(), true);
            count++;
        }
    }
    pages::OpenText(count == 1 ? GetText("STORY_EXTRAS_STUDY_WON_ONE") : Format("STORY_EXTRAS_STUDY_WON", {Number(count)}));
}

bool IsWanted() {
    return pce_GetOption("story_extras.field_study") != 0 && people::IsStoryAt("STG8_END") && !pouch::g_Switch->getGswf(THESIS);
}

void Talk() {
    const Study study = FindStudy();
    if (study.battle == nullptr) {
        people::HandBack();
        if (pouch::AddItem(REWARD)) {
            pouch::g_Switch->setGswf(THESIS, true);
            portAchievementCounterMax("frankly_thesis", 1);
            pages::OpenText(GetText("STORY_EXTRAS_STUDY_THESIS"));
        } else {
            pages::OpenText(GetText("STORY_EXTRAS_STUDY_NO_ROOM"));
        }
        return;
    }
    pages::Page page;
    page.text = [study] {
        return study.others > 0 ? Format("STORY_EXTRAS_STUDY_ASK_OTHERS", {Number(study.count), Number(study.others)})
                                : Format("STORY_EXTRAS_STUDY_ASK", {Number(study.count)});
    };
    page.rows = [study] {
        return std::vector<pages::Row>{{GetText("STORY_EXTRAS_STUDY_GO"),
                                        [study] {
                                            pages::CloseAll();
                                            portDiscoverUsed("field_study");
                                            const Battle battle = *study.battle;
                                            people::Fight(battle.name, [battle](bool isWon) { EndStudy(battle, isWon); });
                                        }},
                                       {GetText("STORY_EXTRAS_STUDY_OTHER_TALK"), [] {
                                            pages::CloseAll();
                                            people::HandBack();
                                            pages::OpenText(GetText("STORY_EXTRAS_STUDY_TALK_AGAIN"));
                                        }}};
    };
    page.noLabel = "STORY_EXTRAS_STUDY_NO";
    page.no = [] { pages::OpenText(GetText("STORY_EXTRAS_STUDY_LATER")); };
    pages::Open(page);
}

const people::Register s_Frankly({"フランクリ", nullptr, "gor_02", 0.0f, 0.0f, 0.0f, 0.0f, IsWanted, Talk});

}  // namespace
}  // namespace pce
