// The enemies' names by the GameCube game's numbers (extern/paper_cut/include/port/battlex.h), and the battles of
// each place (fights_numbers.h).
#include "fights_numbers.h"

#include <string.h>

#include <map>

#include "battle_kit/battle_kit.h"
#include "battle_kit/setup.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "port/battlex.h"
#include "shared/shared.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace fights {
namespace {

using wld::btl::data::BattleGroupData;

/** Nothing reads the battles of the map that is on just now. */
bool CanRead() {
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    return hud::IsInGame() && !hud::IsInBattle() && field != nullptr && field->m_MaplinkManager != nullptr &&
           field->m_MaplinkManager->m_Step == wld::fld::maplink::Manager::STEP_FIELD;
}

std::vector<Group> Read(const std::string& place) {
    std::vector<Group> groups;
    // The game holds one place's battles. The map's own stay loaded, so its handle is enough to give them back.
    const wld::res::ResHandle own = wld::btl::data::g_DisposRes, common = wld::btl::data::g_DisposCommonRes;
    wld::btl::data::LoadMapDispos(place.c_str());
    const wld::res::ResElf* const file =
        wld::btl::data::g_DisposRes.get() != nullptr ? wld::btl::data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    const BattleGroupData* const table =
        file != nullptr ? static_cast<const BattleGroupData*>(file->m_File->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
    for (const BattleGroupData* group = table; group != nullptr && group->name != nullptr; group++) {
        Group entry = {group->name, {}, static_cast<int>(group - table), group->flags == 0 && group->unitNum > 0};
        for (s32 i = 0; i < group->unitNum; i++) {
            if (group->units[i].kindName != nullptr) {
                entry.kinds.push_back(group->units[i].kindName);
            }
        }
        groups.push_back(entry);
    }
    wld::btl::data::g_DisposRes = own;
    wld::btl::data::g_DisposCommonRes = common;
    return groups;
}

/** The game's name of an enemy, "" when there is none. */
std::string GetName(int number) {
    const std::string tag = enemy_maker::GetKindTag(number);
    if (tag == "kurikuri") {
        return shared::ToUtf8(kit::GetTeamName(19));  // the Goomba Bros. are only named as a team
    }
    return tag.empty() ? tag : shared::ToUtf8(hud::GetGameText(("btl_un_" + tag).c_str()));
}

}  // namespace

int GetKindNumber(const std::string& tag) {
    static std::map<std::string, int> s_Numbers;
    if (s_Numbers.empty()) {
        for (int number = 1; enemy_maker::GetKindTag(number)[0] != '\0'; number++) {
            s_Numbers.insert({enemy_maker::GetKindTag(number), number});  // (the first of two with one name)
        }
    }
    const auto found = s_Numbers.find(tag);
    return found != s_Numbers.end() ? found->second : 0;
}

const std::vector<Group>& GetGroups(const std::string& place) {
    static std::map<std::string, std::vector<Group>> s_Places;
    static const std::vector<Group> s_NotYet;
    const auto known = s_Places.find(place);
    if (known != s_Places.end()) {
        return known->second;
    }
    return CanRead() ? s_Places[place] = Read(place) : s_NotYet;
}

void Copy(const std::string& text, char* out, int size) {
    if (out == nullptr || size <= 0) {
        return;
    }
    size_t length = text.size() < static_cast<size_t>(size) ? text.size() : static_cast<size_t>(size) - 1;
    while (length < text.size() && length > 0 && (static_cast<unsigned char>(text[length]) & 0xc0) == 0x80) {
        length--;
    }
    memcpy(out, text.data(), length);
    out[length] = '\0';
}

}  // namespace fights
}  // namespace pce

extern "C" {

const char* portBattlexEnemyName(int kind, char* out, int size) {
    pce::fights::Copy(pce::fights::GetName(kind), out, size);
    return out;
}

}  // extern "C"
