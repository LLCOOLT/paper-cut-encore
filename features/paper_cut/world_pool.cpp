// The randomizer's more finds in this game (port/rando_pool.h): the partners of the linked games and of Luigi, and Kersti, found as
// items, and which of this game's things the badges among the finds are. What was found is kept in the flags that a Paper Cut
// Archipelago slot gates its partners by (portPcApLocked), which linked_members.cpp asks for everybody. After Paper Cut's own
// rando_pool_pc.c.
#include "world_pool.h"

#include <stdio.h>
#include <string.h>

#include <iterator>
#include <string>

#include "encore/open_world.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "linked_items.h"
#include "linked_members.h"
#include "new_items/items.h"
#include "port/ap_native.h"
#include "port/battlex.h"
#include "port/members.h"
#include "port/open_world.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/rando_pool.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "port/spm.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "text_tags.h"
#include "wld/fld/item/data.h"

extern "C" {
int portReplayActive(void);
int portStateSyncCoopGuest(void);
void portSaveStateNotice(const char* text);
int portSsLinked(void);
int portSsOn(void);
}

namespace {

using namespace pce;

const int FLAG_KERSTI_GATE = PORT_GSWF_RANDO_FINDS_FIRST + 18, FLAG_KERSTI_FOUND = PORT_GSWF_RANDO_FINDS_FIRST + 19,
          FLAG_SET_UP = PORT_GSWF_RANDO_FINDS_FIRST + 20;
int GetFindFlag(int bit) { return PORT_GSWF_RANDO_FINDS_FIRST + bit; }
int GetLuigiFlag(int luigis) { return PORT_GSWF_RANDO_RUN_FIRST + 17 + luigis - 1; }

/** Whose partner a find is: the kind (a PORT_FINDS_ bit), and his number there from 1; 0: no partner's. */
unsigned GetKind(int item, int* number) {
    static const struct {
        int first, count;
        unsigned kind;
    } KINDS[] = {{PORT_FIND_PM64, 8, PORT_FINDS_PM64},
                 {PORT_FIND_PIXL, 13, PORT_FINDS_PIXLS},
                 {PORT_FIND_LUIGI, 6, PORT_FINDS_LUIGI},
                 {PORT_FIND_KERSTI, 1, PORT_FINDS_KERSTI}};
    for (const auto& kind : KINDS) {
        if (item >= kind.first && item < kind.first + kind.count) {
            *number = item - kind.first + 1;
            return kind.kind;
        }
    }
    *number = 0;
    return 0;
}
int GetGate(unsigned kind) { return kind == PORT_FINDS_PM64 ? PORT_PCAP_PM64 : kind == PORT_FINDS_PIXLS ? PORT_PCAP_PIXL : PORT_PCAP_LUIGI; }

int GetMember(unsigned kind, int number) {
    return kind == PORT_FINDS_PM64    ? PORT_MEMBER_PM64_FIRST + number - 1
           : kind == PORT_FINDS_PIXLS ? PORT_MEMBER_PIXL_FIRST + number - 1
           : kind == PORT_FINDS_LUIGI ? PORT_MEMBER_LUIGI_FIRST + number - 1
                                      : 0;
}

std::string GetName(int item) {
    int number = 0;
    const unsigned kind = GetKind(item, &number);
    const std::string name = kind == PORT_FINDS_KERSTI ? portTr("Kersti") : kind != 0 ? linked::GetName(GetMember(kind, number)) : "";
    return name.empty() && kind == PORT_FINDS_PM64 ? portTr("Paper Mario 64 partner") : name;
}

/** The game he is from, when it isn't linked here. */
const char* GetMissingGame(unsigned kind) {
    return kind == PORT_FINDS_PM64 && portPm64Linked() == PM64_NONE ? "Paper Mario 64"
           : kind == PORT_FINDS_PIXLS && !portSpmLinked()           ? "Super Paper Mario"
           : kind == PORT_FINDS_KERSTI && !portSsLinked()           ? "Paper Mario: Sticker Star"
                                                                    : nullptr;
}
bool IsKindOn(unsigned kind) {
    return kind == PORT_FINDS_PM64    ? linked::HasPm64Partners()
           : kind == PORT_FINDS_PIXLS ? linked::HasPixls()
           : kind == PORT_FINDS_LUIGI ? linked::HasLuigisPartners()
                                      : portSsOn() != 0;
}

const char MYSTERY[] = "ITEM_USE_NANIGA_OKORUKANA", MISSING_ABOUT[] = "PCE_MISSING_BADGE_ABOUT";

std::string GetId(int item) {
    char id[24];
    snprintf(id, sizeof(id), "PCE_FIND_%03x", static_cast<unsigned>(item));
    return id;
}

bool IsPlaced(int item) {
    return portOpenOn() ? portOpenFindPlaced(item) != 0 : (portRandoPoolRunPlaced() >> (item - PORT_FIND_PARTNER_MIN) & 1u) != 0;
}

/** The file's first look at its finds. */
void SetUp(unsigned finds) {
    int waiting = 0;
    for (int bit = 0; !portOpenOn() && bit < 10; bit++) {
        if ((finds & (1u << bit)) != 0) {
            portSaveFlagPut(GetFindFlag(bit), 1);
        }
    }
    if ((finds & PORT_FINDS_KERSTI) != 0 && IsPlaced(PORT_FIND_KERSTI)) {
        portSaveFlagPut(FLAG_KERSTI_GATE, 1);
        waiting++;
    }
    for (int item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_KERSTI; item++) {
        int number = 0;
        const unsigned kind = GetKind(item, &number);
        if ((finds & kind) == 0) {
            continue;
        }
        // One the seed had no place for comes the usual way, and one with Mario already stays.
        if (!IsPlaced(item) || linked::HasJoined(GetMember(kind, number))) {
            portPcApUnlock(GetGate(kind), number);
        } else {
            waiting++;
        }
    }
    portSaveFlagPut(FLAG_SET_UP, 1);
    fprintf(stderr, "[randopool] this file's finds 0x%X: %d partners wait to be found\n", finds, waiting);
}

/** Whoever joined while the file's run was off stays when it is on again. */
void KeepJoined() {
    for (int item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_KERSTI; item++) {
        int number = 0;
        const unsigned kind = GetKind(item, &number);
        if (!portPcApUnlocked(GetGate(kind), number) && linked::HasJoined(GetMember(kind, number))) {
            portPcApUnlock(GetGate(kind), number);
        }
    }
}

features::EachFrame s_Frame([] {
    static bool s_HasNames = false;
    if (!features::IsInGame()) {
        s_HasNames = false;
        return;
    }
    if (!s_HasNames) {  // (a game linked at the title has its partners' names now)
        s_HasNames = true;
        for (int item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_PARTNER_END; item++) {
            int number = 0;
            const char* const game = GetMissingGame(GetKind(item, &number));
            features::SetText(GetId(item), features::ToWide(GetName(item)));
            features::SetText(GetId(item) + "_ABOUT", paper_cut::ToGameText(game != nullptr
                                                                                ? portTrf("A partner from %s, who joins once it is linked.", game)
                                                                                : portTr("A partner who joins Mario's party.")));
        }
        features::SetText(MISSING_ABOUT, paper_cut::ToGameText(portTr("Link your Paper Mario 64 first: Settings, Games and mods.")));
    }
    if (!portSaveOpen() || portReplayActive() || portStateSyncCoopGuest() || features::IsModeOn()) {
        return;
    }
    static int s_Wait = 0;
    if (++s_Wait < 15) {
        return;
    }
    s_Wait = 0;
    if (portRandoPoolIdle()) {
        KeepJoined();
    }
    const unsigned finds = portRandoPoolFinds();
    if (finds == 0) {
        return;
    }
    if ((finds & (PORT_FINDS_PM64 | PORT_FINDS_PIXLS | PORT_FINDS_LUIGI)) != 0) {
        portPcApMarkFile(portRandoPoolKinds());
    }
    if (!portSaveFlag(FLAG_SET_UP)) {
        SetUp(finds);
    }
    if ((finds & PORT_FINDS_LUIGI) != 0) {
        portPcApLuigiFrame();
    }
});

}  // namespace

namespace pce {
namespace paper_cut {

void AddPoolItems() {
    for (int item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_PARTNER_END; item++) {
        const std::string id = GetId(item);
        new_items::PutPartner(id.c_str(), id, id + "_ABOUT");
    }
    // Paper Mario 64's badges look like a Mystery until that game is linked (linked_items.cpp puts the real ones in their place).
    const auto* const mystery = new_items::GetRow(MYSTERY);
    for (int i = 0; mystery != nullptr && portPm64Linked() == PM64_NONE && i <= PORT_PM64_BADGE_COUNT; i++) {
        new_items::PutThing(linked::GetBadgeId(i).c_str(), MYSTERY, mystery->labelName, MISSING_ABOUT);
    }
}

std::string FindPoolItem(int number) {
    if (number >= PORT_FIND_PARTNER_MIN && number < PORT_FIND_PARTNER_END) {
        return GetId(number);
    }
    static const struct {
        int number;
        const char* id;
    } CUT[] = {{0x149, "PCE_CUT_TRIPLE_DIP"}, {0x14A, "ITEM_BADGE_NANIKA_LUCKY_P"}, {0x151, "ITEM_BADGE_SUPER_CHARGE"}, {0x152, "ITEM_BADGE_SUPER_CHARGE_P"}};
    for (const auto& badge : CUT) {
        if (badge.number == number) {
            return badge.id;
        }
    }
    // (in the order of Paper Cut's own set)
    static const char* const SET[PORT_BADGE_SET_COUNT] = {"GLASS_CANNON", "PAPER_ARMOR", "SECOND_WIND", "CHARMED_LIFE", "LEECH_FOLD",    "SHOWSTOPPER",
                                                          "RUSH_HOUR",    "CHARGE_KIT",  "STOMP_KIT",   "HAMMER_KIT",   "TREASURE_NOSE", "PAPER_SHIELD"};
    if (number >= PORT_BADGE_SET_MIN && number < PORT_BADGE_SET_MIN + PORT_BADGE_SET_COUNT) {
        return std::string("PCE_BADGE_") + SET[number - PORT_BADGE_SET_MIN];
    }
    if (number >= PORT_BADGE_CUSTOM_MIN && number < PORT_BADGE_CUSTOM_MIN + PORT_BADGE_CUSTOM_COUNT) {
        return "PCE_MADE_" + std::to_string(number - PORT_BADGE_CUSTOM_MIN + 1);
    }
    if (number >= PORT_PM64_BADGE_MIN && number < PORT_PM64_BADGE_MIN + PORT_PM64_BADGE_COUNT) {
        return linked::GetBadgeId(number - PORT_PM64_BADGE_MIN);
    }
    return number == PORT_PM64_BADGE2_MIN ? linked::GetBadgeId(PORT_PM64_BADGE_COUNT) : "";
}

std::string GetPoolItemName(const std::string& id) { return FromGameText(new_items::GetName(id).c_str()); }

bool TakePoolItem(const char* id) {
    int item = 0, number = 0;
    unsigned value = 0;
    if (sscanf(id, "PCE_FIND_%x", &value) == 1) {
        item = static_cast<int>(value);
    }
    const unsigned kind = GetKind(item, &number);
    if (kind == 0) {
        return false;
    }
    const int member = GetMember(kind, number);
    if (kind == PORT_FINDS_KERSTI) {
        portSaveFlagPut(FLAG_KERSTI_FOUND, 1);
    } else {
        portPcApUnlock(GetGate(kind), number);
        if (kind == PORT_FINDS_LUIGI) {
            portSaveFlagPut(GetLuigiFlag(number), 1);
        }
        linked::Join(member);
    }
    const std::string name = GetName(item);
    const char* const game = GetMissingGame(kind);
    // (the partner in whose place they stand is away for a while)
    const bool isHostAway = kind != PORT_FINDS_KERSTI && kind != PORT_FINDS_LUIGI && !linked::IsAvailable(member);
    const std::string text = game != nullptr   ? std::string(portTrf("%s was found! They join once %s is linked.", name.c_str(), game))
                             : !IsKindOn(kind) ? std::string(portTrf("%s was found! They join once they're turned on in the settings.", name.c_str()))
                             : isHostAway      ? std::string(portTrf("%s was found! They wait until %s is back.", name.c_str(), linked::GetName(linked::GetPlace(member)).c_str()))
                                               : std::string(portTrf("%s joins the party!", name.c_str()));
    portSaveStateNotice(text.c_str());
    fprintf(stderr, "[randopool] found item 0x%X: %s\n", static_cast<unsigned>(item), text.c_str());
    return true;
}

}  // namespace paper_cut
}  // namespace pce

bool pce_IsFriendLocked(int member) {
    const int luigis = member - PORT_MEMBER_LUIGI_FIRST + 1, pixl = member - PORT_MEMBER_PIXL_FIRST + 1, partner = member - PORT_MEMBER_PM64_FIRST + 1;
    return luigis >= 1 ? portPcApLocked(PORT_PCAP_LUIGI, luigis) != 0
           : pixl >= 1 ? portPcApLocked(PORT_PCAP_PIXL, pixl) != 0
                       : partner >= 1 && portPcApLocked(PORT_PCAP_PM64, partner) != 0;
}

bool pce_IsFriendFound(int member) {
    if (member < PORT_MEMBER_PM64_FIRST || !portSaveOpen() || !portSaveFlag(FLAG_SET_UP)) {
        return false;
    }
    for (int item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_KERSTI; item++) {
        int number = 0;
        const unsigned kind = GetKind(item, &number);
        if (GetMember(kind, number) == member) {
            const int bit = kind == PORT_FINDS_PM64 ? 6 : kind == PORT_FINDS_PIXLS ? 7 : 8;
            return portSaveFlag(GetFindFlag(bit)) && linked::HasJoined(member) && portPcApUnlocked(GetGate(kind), number);
        }
    }
    return false;
}

extern "C" {

int portRandoPoolKerstiLocked(void) { return portSaveOpen() && portSaveFlag(FLAG_KERSTI_GATE) && !portSaveFlag(FLAG_KERSTI_FOUND) && !portRandoPoolIdle(); }

int portRandoPoolLuigiWaits(int luigis) {
    return portSaveOpen() && portSaveFlag(FLAG_SET_UP) && !portPcApOtherSlots() && luigis >= 1 && luigis <= 6 && !portSaveFlag(GetLuigiFlag(luigis));
}

// One of Luigi's partners whom a slot of Paper Cut's own world has sent joins at once.
void portPcApLuigiFrame(void) {
    for (int luigis = 1; luigis <= 6 && linked::HasLuigisPartners() && features::IsFieldFree(); luigis++) {
        const int member = PORT_MEMBER_LUIGI_FIRST + luigis - 1;
        if (portPcApGated(PORT_PCAP_LUIGI) && portPcApUnlocked(PORT_PCAP_LUIGI, luigis) && !portRandoPoolLuigiWaits(luigis) && !linked::HasJoined(member)) {
            linked::Join(member);
            portSaveStateNotice(portTrf("%s joins the party!", linked::GetName(member).c_str()));
        }
    }
}

// A find's name for the logs, "" for one this game hasn't got.
const char* portRandoPoolLogName(int item) {
    static std::string s_Name;
    char name[128];
    const std::string id = item >= PORT_ITEM_MIN || item >= 0x149 ? paper_cut::FindPoolItem(item) : "";
    if (item >= PORT_FIND_PARTNER_MIN) {
        s_Name = GetName(item);
    } else if (!id.empty()) {
        const wld::fld::item::ItemData* const data = wld::fld::item::GetData(id.c_str());
        s_Name = data != nullptr ? paper_cut::GetPoolItemName(id) : "";
    } else {
        s_Name = item < PORT_ITEM_MIN && portApItemShown(item, name, sizeof(name)) >= 0 ? name : "";
    }
    return s_Name.c_str();
}
const char* portRandoPoolMsg(const char*) { return nullptr; }

}  // extern "C"

extern "C" int portRandoPoolDazzle(int number) {
    if (number < 0 || number >= 15 || (portRandoPoolWorldFinds() & PORT_FINDS_PIT) == 0) {
        return 0;
    }
    return portOpenOn() ? portOpenDazzleItem(number) : portRandoPoolRunDazzleItem(number);
}
