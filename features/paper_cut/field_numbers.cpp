// The GameCube game's numbers for this game's names (field_numbers.h).
#include <stdlib.h>
#include <string.h>

#include "encore/open_world.h"
#include "encore/story.h"
#include "field_numbers.h"
#include "hud/hud.h"
#include "mode_kit/story.h"
#include "new_items/folded_slots.h"
#include "pcc/story_events.h"
#include "port/battlex.h"
#include "port/pm64_media.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/ss_thing_list.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace field {
namespace {

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "import_saves/gamecube_tables.inc"

template <size_t Count>
const char* Find(const Pair (&pairs)[Count], int number) {
    for (const Pair& pair : pairs) {
        if (pair.number == number) {
            return pair.name;
        }
    }
    return nullptr;
}

// Each enemy's flag in the Tattle Log is its number behind this one there, and its kind's name behind this start here.
const char TATTLE[] = "GSWF_BTL_MONOSIRI_";
const int FIRST_TATTLE = 4474;

// Paper Cut's badge set in its order (its gPortBadgeSet), and the badge maker's (new_items/badges.cpp).
std::string GetSetBadge(int index) {
    static const char* const BADGES[PORT_BADGE_SET_COUNT] = {"GLASS_CANNON", "PAPER_ARMOR", "SECOND_WIND", "CHARMED_LIFE", "LEECH_FOLD",    "SHOWSTOPPER",
                                                             "RUSH_HOUR",    "CHARGE_KIT",  "STOMP_KIT",   "HAMMER_KIT",   "TREASURE_NOSE", "PAPER_SHIELD"};
    return std::string("PCE_BADGE_") + BADGES[index];
}
const char STAR_FINDER[] = "PCE_STAR_FINDER";
const int STAR_FINDER_NUMBER = 0x16D;
std::string GetLinkedBadge(int index) { return "PCE_PM64_BADGE_" + std::to_string(index); }  // (linked_items.cpp)
std::string GetMadeBadge(int index) { return "PCE_MADE_" + std::to_string(index + 1); }
const char LINKED_FOOD[] = "PCE_PM64_FOOD_";    // (linked_items.cpp)
const char LINKED_THING[] = "PCE_SS_THING_";  // (linked_things.cpp)

bool IsLinkedBadge(int number) {
    return (number >= PORT_PM64_BADGE_MIN && number < PORT_PM64_BADGE_MIN + PORT_PM64_BADGE_COUNT) ||
           (number >= PORT_PM64_BADGE2_MIN && number < PORT_PM64_BADGE2_MIN + PORT_PM64_BADGE2_COUNT);
}
bool IsLinkedThing(int number) { return number >= PORT_SS_THING_MIN && number < PORT_SS_THING_MIN + PORT_SS_THINGS; }

}  // namespace

const char* GetItemName(int number) {
    const char* const name = number >= OWN_ITEMS_FIRST ? Find(OWN_ITEMS, number) : Find(ITEMS, number);
    return name != nullptr && wld::fld::item::GetData(name) != nullptr ? name : nullptr;
}

int GetItemNumber(const char* name) {
    if (name == nullptr || name[0] == '\0') {
        return 0;
    }
    for (const Pair& item : ITEMS) {
        if (strcmp(item.name, name) == 0) {
            return item.number;
        }
    }
    for (const Pair& item : OWN_ITEMS) {
        if (strcmp(item.name, name) == 0) {
            return item.number;
        }
    }
    return 0;
}

int GetBadgeNumber(const std::string& badge) {
    const int number = GetItemNumber(badge.c_str());
    if (number != 0) {
        return number;
    }
    if (badge == STAR_FINDER) {
        return STAR_FINDER_NUMBER;
    }
    for (int i = 0; i < PORT_BADGE_SET_COUNT; i++) {
        if (badge == GetSetBadge(i)) {
            return PORT_BADGE_SET_MIN + i;
        }
    }
    for (int i = 0; i < PORT_BADGE_CUSTOM_COUNT; i++) {
        if (badge == GetMadeBadge(i)) {
            return PORT_BADGE_CUSTOM_MIN + i;
        }
    }
    for (int i = 0; i < PORT_PM64_BADGE_COUNT + PORT_PM64_BADGE2_COUNT; i++) {
        if (badge == GetLinkedBadge(i)) {
            return i < PORT_PM64_BADGE_COUNT ? PORT_PM64_BADGE_MIN + i : PORT_PM64_BADGE2_MIN + i - PORT_PM64_BADGE_COUNT;
        }
    }
    const int slot = new_items::GetFoldedSlot(badge);
    return slot >= 0 ? PORT_BADGE_COMBO_MIN + slot : 0;
}

bool IsLinkedItem(int number) { return IsLinkedBadge(number) || portPm64FoodIs(number) || IsLinkedThing(number); }

bool IsLinkedItemOn(int number) {
    static const int* const s_Things = portSettingsDeclare("ss_things", 1, 0, 1);
    return IsLinkedBadge(number)        ? portPm64BadgesActive() != 0
           : portPm64FoodIs(number) != 0 ? portPm64FoodActive() != 0
           : IsLinkedThing(number)       ? *s_Things != 0 && portSsOn() != 0 && !portStateSyncOn() && !portReplayActive()
                                         : false;
}

const char* GetEditedItemName(int number) {
    if (!IsLinkedItem(number)) {
        return GetItemName(number);
    }
    if (IsLinkedBadge(number)) {
        return GetBadgeName(number);
    }
    const std::string item = IsLinkedThing(number) ? LINKED_THING + std::to_string(number - PORT_SS_THING_MIN)
                                                   : LINKED_FOOD + std::to_string(number - PORT_PM64_FOOD_MIN);
    const wld::fld::item::ItemData* const row = wld::fld::item::GetData(item.c_str());
    return row != nullptr ? row->id : nullptr;
}

int GetEditedItemNumber(const std::string& item) {
    const auto begins = [&item](const char* with) { return item.compare(0, strlen(with), with) == 0; };
    if (begins(LINKED_FOOD)) {
        return PORT_PM64_FOOD_MIN + atoi(item.c_str() + strlen(LINKED_FOOD));
    }
    if (begins(LINKED_THING)) {
        return PORT_SS_THING_MIN + atoi(item.c_str() + strlen(LINKED_THING));
    }
    const int number = GetItemNumber(item.c_str());
    const int badge = number == 0 ? GetBadgeNumber(item) : 0;
    return IsLinkedBadge(badge) ? badge : number;
}

const char* GetBadgeName(int number) {
    const auto isIn = [number](int first, int count) { return number >= first && number < first + count; };
    std::string badge;
    if (isIn(PORT_BADGE_COMBO_MIN, PORT_BADGE_COMBO_COUNT)) {
        return new_items::GetFoldedOfSlot(number - PORT_BADGE_COMBO_MIN);
    }
    if (isIn(PORT_BADGE_SET_MIN, PORT_BADGE_SET_COUNT)) {
        badge = GetSetBadge(number - PORT_BADGE_SET_MIN);
    } else if (isIn(PORT_BADGE_CUSTOM_MIN, PORT_BADGE_CUSTOM_COUNT)) {
        badge = GetMadeBadge(number - PORT_BADGE_CUSTOM_MIN);
    } else if (isIn(PORT_PM64_BADGE_MIN, PORT_PM64_BADGE_COUNT)) {
        badge = GetLinkedBadge(number - PORT_PM64_BADGE_MIN);
    } else if (isIn(PORT_PM64_BADGE2_MIN, PORT_PM64_BADGE2_COUNT)) {
        badge = GetLinkedBadge(number - PORT_PM64_BADGE2_MIN + PORT_PM64_BADGE_COUNT);
    } else if (number == STAR_FINDER_NUMBER) {
        badge = STAR_FINDER;
    } else {
        return GetItemName(number);
    }
    const wld::fld::item::ItemData* const row = wld::fld::item::GetData(badge.c_str());
    return row != nullptr ? row->id : nullptr;
}

const char* GetFlagName(int number) { return Find(FLAGS, number); }
const char* GetWordName(int number) { return Find(WORDS, number); }

bool IsSet(const std::string& name) { return pouch::g_Switch != nullptr && pouch::g_Switch->getGswf(name.c_str()); }

bool IsSet(int number) {
    const char* const name = GetFlagName(number);
    return name != nullptr && IsSet(std::string(name));
}

int GetEnemyNumber(const std::string& kind) {
    const std::string wanted = TATTLE + kind;
    for (const Pair& flag : FLAGS) {
        if (wanted == flag.name) {
            return flag.number - FIRST_TATTLE;
        }
    }
    return 0;
}

int GetStory() {
    if (!shared::IsInGame() || pouch::g_PouchData == nullptr) {
        return -1;
    }
    // (asked for in every frame, and it changes a few hundred times in a whole game)
    static std::string s_Event;
    static int s_Step = 0;
    if (s_Event == pouch::g_PouchData->gswEvent) {
        return s_Step;
    }
    const s32 now = pouch::pce_FindStoryEvent(pouch::g_PouchData->gswEvent);
    int step = 0;
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        const s32 place = pouch::pce_FindStoryEvent(event.name);
        if (place >= 0 && place <= now && event.number > step) {
            step = event.number;
        }
    }
    s_Event = pouch::g_PouchData->gswEvent;
    s_Step = step;
    return step;
}

bool HasReached(int step) { return GetStory() >= 0 && (pce_IsOpenWorld() ? modes::HasReached(step) : GetStory() >= step); }

void SetStory(int step) {
    const pcc::story::StoryEvent* best = nullptr;
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (event.number <= step && pouch::pce_FindStoryEvent(event.name) >= 0 &&
            (best == nullptr || event.number > best->number)) {
            best = &event;
        }
    }
    if (best != nullptr) {
        pouch::GswEvent().set_v_direct(as::string(best->name));
    }
}

std::string GetGameText(const char* label) { return shared::ToUtf8(hud::GetGameText(label)); }

int Copy(const std::string& text, char* out, int size) {
    if (size <= 0) {
        return 0;
    }
    size_t length = text.size() < static_cast<size_t>(size) ? text.size() : static_cast<size_t>(size) - 1;
    while (length < text.size() && length > 0 && (text[length] & 0xC0) == 0x80) {
        length--;
    }
    memcpy(out, text.data(), length);
    out[length] = '\0';
    return static_cast<int>(length);
}

}  // namespace field
}  // namespace pce
