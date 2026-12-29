// The Practice page's badges, partners and rooms (port/practice_more.h): a badge given and worn at once, the partners' HP and
// rank, and a warp to any room. The map of the rooms is features/warps'.
//
// A friend from a linked game or from Luigi's story has no HP and no rank of his own here: he has those of the partner in
// whose place he stands (linked_members.h). His row shows and sets the partner's.
#include <stdio.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "encore/features.h"
#include "encore/tools.h"
#include "field_numbers.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "linked_members.h"
#include "online/online.h"
#include "port/members.h"
#include "port/place_names.h"
#include "port/practice.h"
#include "port/practice_more.h"
#include "port/practice_tools.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "warps/warps.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/player/player.h"

void pce_RecountBattleBadges();  // field_practice.cpp

namespace {

using namespace pce;
using pouch::g_PouchData;
using wld::btl::unit::BTLUNIT;

const int KIND_BADGE = 1;
const int LAST_RANK = 2;
const int MAX_HP = 999;

/** The partner's unit while he is in a battle: his HP is there then, and the battle's end writes it back. */
BTLUNIT* GetBattlePartner(int partner) {
    if (!tools::IsInBattle() || wld::btl::g_BattleWork == nullptr) {
        return nullptr;
    }
    BTLUNIT* const unit = wld::btl::g_BattleWork->getParty();
    return unit != nullptr && g_PouchData->followingParty == partner ? unit : nullptr;
}

/** The partner whose HP and rank the member has. */
int GetPartner(int member) {
    return member >= 1 && member < PORT_MEMBER_PM64_FIRST ? member : linked::GetPlace(member);
}

bool IsLinkedMember(int member) { return member >= PORT_MEMBER_PM64_FIRST && member < PORT_MEMBER_COUNT; }

std::vector<std::string> FindRooms() {
    std::vector<std::string> rooms;
    for (const std::string& map : tools::GetMaps()) {
        // (the maps without a named area are the game's own, such as the title's)
        if (warps::HasAreaName(map)) {
            rooms.push_back(map);
        }
    }
    std::sort(rooms.begin(), rooms.end());
    return rooms;
}

const std::vector<std::string>& GetRooms() {
    static std::vector<std::string> s_Rooms;
    if (s_Rooms.empty() && portPracticeInGame()) {
        s_Rooms = FindRooms();
    }
    return s_Rooms;
}

struct Warp {
    std::string map, entrance;
};
Warp s_Warp;
std::atomic<bool> s_IsWarpAsked{false}, s_IsMapAsked{false};

/** (the page is drawn between the frames; the game's scene is left from inside one) */
features::EachFrame s_Frame([] {
    if (s_IsWarpAsked.exchange(false)) {
        const Warp warp = s_Warp;
        features::CloseAllPages();
        tools::WhenFree([warp] {
            if (portRoomWarpRefusal() != nullptr) {
                return;
            }
            const bool isGoing = tools::Restart([warp] {
                g_PouchData->mapName = warp.map;
                g_PouchData->beroName = warp.entrance;
            });
            if (isGoing) {
                portPracticeTaint();
                fprintf(stderr, "[practice] warp: %s %s\n", warp.map.c_str(), warp.entrance.c_str());
            }
        });
    }
    if (s_IsMapAsked.exchange(false) && portWarpMapRefusal() == nullptr) {
        tools::WhenFree([] { warps::OpenMap(); });
    }
});

}  // namespace

extern "C" {

// ---------------------------------------------------------------------------------------------------------------------
// Badges
// ---------------------------------------------------------------------------------------------------------------------

int portPracticeGiveBadgeWorn(int id) {
    const char* const item = field::GetEditedItemName(id);
    if (!portPracticeCanEdit() || !portPracticeItemListedIn(KIND_BADGE, id) || item == nullptr) {
        return 0;
    }
    if (!g_PouchData->canGetItem(item) || !g_PouchData->getItem(item)) {
        return 0;
    }
    g_PouchData->equipBadge(item);
    g_PouchData->reviseMarioParam();
    g_PouchData->revisePartyParam();
    pce_RecountBattleBadges();
    portPracticeTaint();
    return 1;
}

// ---------------------------------------------------------------------------------------------------------------------
// Partners
// ---------------------------------------------------------------------------------------------------------------------

int portPracticeParty(int partner, int field) {
    if (!portPracticeInGame() || partner < 1 || partner >= pouch::PARTY_COUNT || !g_PouchData->party[partner].joined) {
        return -1;
    }
    const pouch::PouchParty& kept = g_PouchData->party[partner];
    const BTLUNIT* const unit = GetBattlePartner(partner);
    switch (field) {
    case PORT_PARTY_HP: return unit != nullptr ? unit->m_Hp : kept.hp;
    case PORT_PARTY_MAX_HP: return unit != nullptr ? unit->m_MaxHp : kept.maxHp;
    case PORT_PARTY_RANK: return kept.lv;
    }
    return -1;
}

void portPracticeSetParty(int partner, int field, int value) {
    if (portPracticeParty(partner, field) < 0 || !portPracticeCanEdit()) {
        return;
    }
    pouch::PouchParty& kept = g_PouchData->party[partner];
    BTLUNIT* const unit = GetBattlePartner(partner);
    switch (field) {
    case PORT_PARTY_HP:
        kept.hp = static_cast<s16>(std::clamp<int>(value, 0, kept.maxHp));
        break;
    case PORT_PARTY_MAX_HP:
        kept.maxHp = kept.maxHpBase = static_cast<s16>(std::clamp(value, 1, MAX_HP));
        kept.hp = std::min(kept.hp, kept.maxHp);
        break;
    case PORT_PARTY_RANK:
        // as Merlon's rank-up: the rank's HP, and all of it
        kept.lv = static_cast<s16>(std::clamp(value, 0, LAST_RANK));
        g_PouchData->revisePartyParam();
        kept.hp = kept.maxHp;
        break;
    }
    if (unit != nullptr) {
        unit->m_MaxHp = kept.maxHp;
        unit->m_Hp = kept.hp;
        unit->checkPinchStatus(true);
    }
    portPracticeTaint();
}

const char* portPracticePartyName(int partner, char* out, int size) {
    // (the game's labels go by the same numbers, from 0)
    const std::u16string* const name = features::FindText(("name_party" + std::to_string(partner - 1)).c_str());
    static const char* const NAMES[pouch::PARTY_COUNT] = {"?", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
    const bool isPartner = partner >= 1 && partner < pouch::PARTY_COUNT;
    const std::string text = isPartner && name != nullptr ? shared::ToUtf8(*name) : NAMES[isPartner ? partner : 0];
    field::Copy(text, out, size);
    return out;
}

/** (a name is asked for above by the partner himself: nobody stands in his place there) */
int portMemberOwnLooks(int) { return 0; }

/** "" for one who isn't in this game. */
const char* portMemberName(int member) {
    static std::string s_Names[PORT_MEMBER_COUNT];
    if (!IsLinkedMember(member) || linked::GetPlace(member) == 0) {
        return "";
    }
    s_Names[member] = linked::GetName(member);
    return s_Names[member].c_str();
}

int portPracticeMember(int member, int field) {
    const int partner = GetPartner(member);
    return partner == 0 || (IsLinkedMember(member) && !linked::HasJoined(member)) ? -1 : portPracticeParty(partner, field);
}

int portPracticeMemberMaxHpSettable(int member) { return member >= 1 && member < PORT_MEMBER_PM64_FIRST ? 1 : 0; }

void portPracticeSetMember(int member, int field, int value) {
    if (portPracticeMember(member, field) >= 0) {
        portPracticeSetParty(GetPartner(member), field, value);
    }
}

int portPracticeMemberJoin(int member) {
    if (!portPracticeCanEdit() || !IsLinkedMember(member) || linked::GetPlace(member) == 0 || linked::HasJoined(member)) {
        return 0;
    }
    linked::Join(member);
    portPracticeTaint();
    return 1;
}

// (a test asks for a tab there)
int portPracticePartyTabTake(void) { return -1; }

// ---------------------------------------------------------------------------------------------------------------------
// Rooms
// ---------------------------------------------------------------------------------------------------------------------

int portRoomWarpCount(void) { return static_cast<int>(GetRooms().size()); }

const char* portRoomWarpMap(int i) { return i >= 0 && i < portRoomWarpCount() ? GetRooms()[i].c_str() : ""; }

const char* portRoomWarpArea(int i) {
    static std::string s_Names[64];  // the page holds one at a time
    static int s_Next = 0;
    if (i < 0 || i >= portRoomWarpCount()) {
        return "";
    }
    std::string& name = s_Names[s_Next++ % 64];
    name = shared::ToUtf8(warps::GetAreaName(GetRooms()[i]));
    return name.c_str();
}

int portRoomWarpEntrances(const char* map, const char** out, int max) {
    // the room asked for last: the page asks in every frame
    static std::string s_Map;
    static std::vector<std::string> s_Entrances;
    if (map == nullptr) {
        return 0;
    }
    if (s_Map != map) {
        s_Map = map;
        s_Entrances = tools::GetEntrances(map);
    }
    int count = 0;
    for (const std::string& entrance : s_Entrances) {
        if (count < max) {
            out[count++] = entrance.c_str();
        }
    }
    return count;
}

const char* portRoomWarpRefusal(void) {
    if (!pce_IsReplayOff()) {
        return "Not while a replay records or plays.";
    }
    if (online::IsTogether()) {
        return "Not while playing online.";
    }
    if (!portPracticeInGame() || tools::IsInBattle() || tools::GetMario() == nullptr) {
        return "Only in the field.";
    }
    return portPracticeModeRefusal();
}

int portRoomWarpRequest(const char* map, const char* entrance) {
    if (portRoomWarpRefusal() != nullptr || map == nullptr || map[0] == '\0') {
        return 0;
    }
    const char* first = nullptr;
    if (entrance == nullptr && portRoomWarpEntrances(map, &first, 1) > 0) {
        entrance = first;  // the safe one: the room's first way in
    }
    s_Warp = {map, entrance != nullptr ? entrance : ""};
    s_IsWarpAsked = true;
    return 1;
}

const char* portWarpMapRefusal(void) { return portRoomWarpRefusal(); }
void portWarpMapRequest(void) { s_IsMapAsked = true; }
const char* portWarpMapAbout(void) { return portTr("Every room of the world: pick an area, then a room, then a way in."); }

}  // extern "C"
