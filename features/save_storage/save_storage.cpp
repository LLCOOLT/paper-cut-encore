// Storage at every Save Block: a page to store items and take them out, before the block saves.

#include <cstring>
#include <string>
#include <vector>

#include "../paper_cut/comfort_setting.h"
#include "as/context.h"
#include "as/script.h"
#include "encore/features.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace {

using namespace pce;

const char NO_ITEM[] = "ITEM_NULL";
const paper_cut::Setting s_IsOn("storage_anywhere");
bool s_IsOffered = false;

template <int COUNT>
int CountItems(const std::string (&items)[COUNT]) {
    int count = 0;
    for (const std::string& item : items) {
        count += item != NO_ITEM;
    }
    return count;
}

std::u16string GetItemName(const std::string& item) {
    const wld::fld::item::ItemData* data = wld::fld::data::GetItemData(item.c_str());
    return data != nullptr && data->labelName != nullptr ? hud::GetGameText(data->labelName) : std::u16string();
}

int GetFreeKept() {
    return pouch::g_PouchData != nullptr ? pouch::KEEP_ITEM_COUNT - CountItems(pouch::g_PouchData->keepItems) : 0;
}

/** The items that can go one way, one row for each. */
std::vector<shared::Row> MakeRows(bool isStoring) {
    std::vector<shared::Row> rows;
    if (pouch::g_PouchData == nullptr) {
        return rows;
    }
    pouch::PouchData& pouch = *pouch::g_PouchData;
    if (isStoring ? GetFreeKept() <= 0 : pouch.getEmptyHaveItemCount() <= 0) {
        return rows;
    }
    const std::string* items = isStoring ? pouch.haveItems : pouch.keepItems;
    const int count = isStoring ? pouch::HAVE_ITEM_COUNT : pouch::KEEP_ITEM_COUNT;
    for (int i = 0; i < count; i++) {
        const std::string item = items[i];
        if (item == NO_ITEM) {
            continue;
        }
        rows.push_back({GetItemName(item), [isStoring, item, i] {
                            pouch::PouchData& pouch = *pouch::g_PouchData;
                            if (isStoring) {
                                if (GetFreeKept() > 0 && pouch.removeItemIndex(item.c_str(), i)) {
                                    pouch.addKeepItem(item.c_str());
                                }
                            } else if (pouch.getEmptyHaveItemCount() > 0 && pouch.removeKeepItemIndex(item.c_str(), i)) {
                                pouch.getItem(item.c_str());
                            }
                        }});
    }
    return rows;
}

void OpenItems(bool isStoring) {
    shared::Page page;
    page.text = [isStoring] {
        if (MakeRows(isStoring).empty()) {
            return shared::GetText(isStoring ? "SAVE_STORAGE_NONE_STORE" : "SAVE_STORAGE_NONE_TAKE");
        }
        return shared::GetText(isStoring ? "SAVE_STORAGE_WHICH_STORE" : "SAVE_STORAGE_WHICH_TAKE");
    };
    page.rows = [isStoring] { return MakeRows(isStoring); };
    shared::OpenPage(page);
}

void OpenStorage() {
    if (pouch::g_PouchData == nullptr) {
        return;
    }
    shared::Page page;
    page.text = [] {
        if (pouch::g_PouchData == nullptr) {
            return std::u16string();
        }
        pouch::PouchData& pouch = *pouch::g_PouchData;
        const int have = CountItems(pouch.haveItems);
        return shared::GetText("SAVE_STORAGE_PAGE",
                               {hud::ToText(have), hud::ToText(have + pouch.getEmptyHaveItemCount()),
                                hud::ToText(CountItems(pouch.keepItems)), hud::ToText(pouch::KEEP_ITEM_COUNT)});
    };
    page.rows = [] {
        return std::vector<shared::Row>{{shared::GetText("SAVE_STORAGE_STORE"), [] { OpenItems(true); }},
                                        {shared::GetText("SAVE_STORAGE_TAKE"), [] { OpenItems(false); }}};
    };
    shared::OpenPage(page);
}

}  // namespace

/**
 * A script stops the countdown, which a Save Block does first of all. True as long as the script has to wait for the
 * storage; it asks again in each frame.
 *
 * Not proven in play: that Mario, who has just hit the block, gets back to the ground and then sees the page.
 */
bool pce_IsStorageOpen() {
    const as::Context* context = as::Context::current();
    const as::Script* script = context != nullptr ? context->m_Script.get() : nullptr;
    if (script == nullptr || strstr(script->m_Name, "BlockSave") == nullptr) {
        return false;
    }
    if (as::Context::running()->isFirstCall()) {
        // Mario may have left the room while an earlier block still waited.
        s_IsOffered = false;
    }
    if (s_IsOffered) {
        s_IsOffered = shared::IsPageOpen();
        return s_IsOffered;
    }
    if (!s_IsOn.IsOn() || features::IsModeOn() ||
        (pouch::g_PouchData->countDown.flags & pouch::COUNTDOWN_RUNNING) != 0) {
        return false;
    }
    shared::CloseAllPages();
    OpenStorage();
    s_IsOffered = true;
    return true;
}

void pce_OpenItemStorage() {
    if (pouch::g_PouchData == nullptr) {
        return;
    }
    shared::CloseAllPages();
    OpenStorage();
}
