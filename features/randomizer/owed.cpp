#include "owed.h"

#include <set>

#include "encore/features.h"
#include "find_notice.h"
#include "framework/mode.h"
#include "places.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "seed.h"
#include "tool_kit/tools.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace randomizer {
namespace {

const char COUNT_NAME[] = "PCE_RANDOMIZER_OWED";
const int GIVE_FRAMES = 40;  // between two items

int s_Wait = 0;

std::string GetCountName(const std::string& item) { return std::string(COUNT_NAME) + "_" + item; }

void Add(const std::string& name, s32 change) { pouch::g_Switch->setGsw(name.c_str(), pouch::g_Switch->getGsw(name.c_str()) + change); }

void Update() {
    if (s_Wait > 0) {
        s_Wait--;
        return;
    }
    if (!tools::IsFieldFree() || features::IsModeOn() || pouch::g_Switch->getGsw(COUNT_NAME) <= 0) {
        return;
    }
    s_Wait = GIVE_FRAMES;
    std::set<std::string> items;
    for (const Place& place : GetTable().places) {
        items.insert(place.item);
    }
    for (const std::string& item : items) {
        const std::string name = GetCountName(item);
        if (pouch::g_Switch->getGsw(name.c_str()) > 0 && pouch::g_PouchData->canGetItem(item.c_str())) {
            pouch::g_PouchData->getItem(item.c_str());
            wld::fld::item::SetCollected(as::string(item.c_str()));
            Add(name, -1);
            Add(COUNT_NAME, -1);
            ShowFind(GetImportance(item), GetItemName(item));
            return;
        }
    }
}
tools::Task s_Task(Update);

}  // namespace

void Owe(const std::string& item) {
    Add(GetCountName(item), 1);
    Add(COUNT_NAME, 1);
}

}  // namespace randomizer
}  // namespace pce
