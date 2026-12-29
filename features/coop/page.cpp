// The badges that players 2 to 4 choose for the partners they play, under Paper Cut's row for them (docs/PLAYERS.md). How many of each a player wears is kept in the game's list of story words, as their numbers are.

#include <imgui.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "../shared/shared.h"
#include "coop.h"
#include "encore/coop.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/online_rows.h"
#include "player_card.h"
#include "port/file_notes.h"
#include "port/gameplus.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace coop {
namespace {

using wld::btl::unit::BTLUNIT;

const paper_cut::Row s_OwnBadges("coop_own_badges", 0);

const char NO_ITEM[] = "ITEM_NULL";
// These work for everybody, whoever wears them, so they stay Mario's.
const char* const COMMON_BADGES[] = {"ITEM_BADGE_COIN_MODORU", "ITEM_BADGE_AC_EASY", "ITEM_BADGE_AC_DIFFICULT"};

/** The badges for partners are named "ITEM_BADGE_<name>_P". */
bool IsForPartners(const std::string& badge) {
    return badge.size() > 2 && badge.compare(badge.size() - 2, 2, "_P") == 0 && badge.compare(0, 11, "ITEM_BADGE_") == 0;
}

std::string GetWord(int player, const std::string& badge) { return "PCE_COOP_P" + std::to_string(player + 1) + "_" + badge; }

s32 GetWorn(int player, const std::string& badge) { return pouch::g_Switch->getGsw(GetWord(player, badge).c_str()); }

/** The kinds of badges for partners that Mario has. */
std::set<std::string> GetKinds() {
    std::set<std::string> kinds;
    for (const std::string& badge : pouch::g_PouchData->haveBadges) {
        if (IsForPartners(badge)) {
            kinds.insert(badge);
        }
    }
    return kinds;
}

/** How many of a badge neither Mario nor another player wears. */
s32 GetFree(int player, const std::string& badge) {
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    s32 count = static_cast<s32>(std::count(std::begin(pouch.haveBadges), std::end(pouch.haveBadges), badge) -
                                 std::count(std::begin(pouch.equipBadges), std::end(pouch.equipBadges), badge));
    for (int other = 1; other < PLAYER_COUNT; other++) {
        count -= other != player ? GetWorn(other, badge) : 0;
    }
    return std::max(count, 0);
}

s32 GetCost(const std::string& badge) {
    const wld::fld::item::ItemData* data = wld::fld::data::GetItemData(badge.c_str());
    return data != nullptr ? data->needBp : 0;
}

s32 GetUsedBp(int player) {
    s32 cost = 0;
    for (const std::string& badge : GetKinds()) {
        cost += std::min(GetWorn(player, badge), GetFree(player, badge)) * GetCost(badge);
    }
    return cost;
}

/** With partners of their own the players have BP of their own; without them they share what Mario leaves. */
s32 GetFreeBp(int player) {
    if (HasOwnPartners()) {
        return GetStats(player).bp - GetUsedBp(player);
    }
    s32 left = pouch::g_PouchData->unallocatedBp;
    for (int other = 1; other < PLAYER_COUNT; other++) {
        left -= GetUsedBp(other);
    }
    return left;
}

// Which set a player's partner wears: Mario's own badges as in the game, ones picked one by one, or one of the file's loadouts.
enum { SET_MARIOS, SET_PICKED, SET_LOADOUTS };
std::string GetSetWord(int player) { return "PCE_COOP_P" + std::to_string(player + 1) + "_SET"; }
s32 GetSet(int player) { return pouch::g_Switch->getGsw(GetSetWord(player).c_str()); }

/** One more of the badge, or none when there is no other or it costs too much. */
void Step(int player, const std::string& badge) {
    pouch::g_Switch->setGsw(GetSetWord(player).c_str(), SET_PICKED);
    const s32 worn = GetWorn(player, badge);
    const bool canAdd = worn < GetFree(player, badge) && GetCost(badge) <= GetFreeBp(player);
    pouch::g_Switch->setGsw(GetWord(player, badge).c_str(), canAdd ? worn + 1 : 0);
}

std::u16string GetPartnerName(int player) {
    const s32 id = GetPlayedPartner(player);
    return id > 0 && id < pouch::PARTY_COUNT ? hud::GetGameText(pouch::g_PouchData->getPartyName(id)) : std::u16string();
}

/** Under the row "Co-op players' own badges": what each player who is there wears. A press puts on one more, or takes all off. */
void DrawBadges(int) {
    if (s_OwnBadges == 0) {
        return;
    }
    if (!features::IsInGame() || pouch::g_PouchData == nullptr || GetPlayerCount() < 2) {
        ImGui::TextDisabled("%s", portTr("Players 2 to 4 pick theirs here while they play."));
        return;
    }
    const std::set<std::string> kinds = GetKinds();
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (!IsPlaying(player)) {
            continue;
        }
        ImGui::PushID(player);
        const std::string partner = shared::ToUtf8(GetPartnerName(player));
        ImGui::Text("%dP %s  BP %d", player + 1, partner.c_str(), static_cast<int>(GetFreeBp(player)));
        for (const std::string& badge : kinds) {
            const wld::fld::item::ItemData* data = wld::fld::data::GetItemData(badge.c_str());
            if (data == nullptr) {
                continue;
            }
            const s32 worn = std::min(GetWorn(player, badge), GetFree(player, badge));
            char label[256];
            snprintf(label, sizeof(label), "%s  %d BP  x%d##%s", shared::ToUtf8(hud::GetGameText(data->labelName)).c_str(),
                     static_cast<int>(data->needBp), static_cast<int>(worn), badge.c_str());
            if (ImGui::SmallButton(label)) {
                Step(player, badge);
            }
        }
        ImGui::PopID();
    }
}

}  // namespace

bool HasOwnBadges() { return s_OwnBadges != 0; }
s32 GetFreeOwnBp(int player) { return GetFreeBp(player); }
void StepOwnBadge(int player, const std::string& id) { Step(player, id); }

std::u16string GetBadgeSetName(int player) {
    const s32 set = GetSet(player);
    char name[PORT_LOADOUT_NAME] = {};
    if (set >= SET_LOADOUTS && portLoadoutGet(set - SET_LOADOUTS, name, sizeof(name)) >= 0) {
        return features::ToWide(name);
    }
    return features::ToWide(portTr(set == SET_MARIOS ? "Mario's" : "Own"));
}

void StepBadgeSet(int player, int side) {
    // (a loadout without badges for partners would only take everything off, but it is the player's own choice)
    const int count = SET_LOADOUTS + PORT_LOADOUT_COUNT;
    int set = GetSet(player);
    do {
        set = (set + side + count) % count;
    } while (set >= SET_LOADOUTS && portLoadoutGet(set - SET_LOADOUTS, nullptr, 0) <= 0);
    if (set >= SET_LOADOUTS) {
        short numbers[PORT_LOADOUT_MAX];
        const int worn = portLoadoutBadges(set - SET_LOADOUTS, numbers, PORT_LOADOUT_MAX);
        for (const std::string& kind : GetKinds()) {
            pouch::g_Switch->setGsw(GetWord(player, kind).c_str(), 0);
        }
        for (int i = 0; i < worn; i++) {
            const char* const id = field::GetBadgeName(numbers[i]);
            if (id != nullptr && IsForPartners(id) && GetWorn(player, id) < GetFree(player, id) && GetCost(id) <= GetFreeBp(player)) {
                pouch::g_Switch->setGsw(GetWord(player, id).c_str(), GetWorn(player, id) + 1);
            }
        }
    }
    pouch::g_Switch->setGsw(GetSetWord(player).c_str(), set);
}

std::vector<OwnBadge> GetOwnBadges(int player) {
    std::vector<OwnBadge> badges;
    for (const std::string& kind : GetKinds()) {
        if (const wld::fld::item::ItemData* data = wld::fld::data::GetItemData(kind.c_str())) {
            badges.push_back({kind, hud::GetGameText(data->labelName), data->needBp, std::min(GetWorn(player, kind), GetFree(player, kind))});
        }
    }
    return badges;
}

namespace {

features::EachFrame s_Frame([] {
    static bool s_IsAdded = false;  // (once the row itself is there, which is before main)
    if (!s_IsAdded) {
        s_IsAdded = true;
        portSettingsSetBelow("coop_own_badges", DrawBadges);
        portSettingsSetBelow("player_colours", [](int) { SetPageUp(); });
    }
});

}  // namespace

void WearOwnBadges(BTLUNIT* unit, int player) {
    if (s_OwnBadges == 0 || player == 0 || !IsPlaying(player) || GetSet(player) == SET_MARIOS) {
        return;
    }
    const s32 hp = unit->m_Hp;
    unit->equipItems(wld::btl::unit::EQUIP_CLEAR, NO_ITEM, false);
    for (const std::string& badge : pouch::g_PouchData->equipBadges) {
        for (const char* common : COMMON_BADGES) {
            if (badge == common) {
                unit->equipItem(wld::btl::unit::EQUIP_PARTY, badge);
            }
        }
    }
    for (const std::string& badge : GetKinds()) {
        for (s32 i = std::min(GetWorn(player, badge), GetFree(player, badge)); i > 0; i--) {
            unit->equipItem(wld::btl::unit::EQUIP_PARTY, badge);
        }
    }
    unit->reviseHpFp(false);
    unit->m_Hp = static_cast<s16>(std::min<s32>(hp, unit->m_MaxHp));
}

}  // namespace coop
}  // namespace pce
