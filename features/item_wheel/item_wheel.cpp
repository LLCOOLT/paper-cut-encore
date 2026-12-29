// A list and not yet a wheel: the port has no way of its own to draw a ring of icons over the field.
#include "item_wheel.h"

#include <string>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "framework/scripts.h"
#include "hid/manager.h"
#include "list_window/list_window.h"
#include "pouch/pouch.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace item_wheel {
namespace {

struct Choice {
    std::string id;
    s32 slot;
};
Choice s_Choice;
bool s_IsChosen = false;
as::ScriptHandle s_Script;

as::string GetItem() {
    as::Context::current()->done();
    return as::string(s_Choice.id.c_str());
}

/** The item was used: it leaves the bag. */
void TakeItem() {
    as::Context::current()->done();
    pouch::g_PouchData->removeItemIndex(s_Choice.id.c_str(), s_Choice.slot);
}

as::RegisterNamespace s_Namespace("item_wheel");
as::RegisterGlobalFunction s_GetItem("item_wheel", asFUNCTION(GetItem), "string GetItem()");
as::RegisterGlobalFunction s_TakeItem("item_wheel", asFUNCTION(TakeItem), "void TakeItem()");

/** One row for each kind of item, with how many there are. */
void OpenList() {
    std::vector<Choice> choices;
    std::vector<int> counts;
    std::vector<std::u16string> rows;
    for (s32 slot = 0; slot < pouch::HAVE_ITEM_COUNT; slot++) {
        const std::string& id = pouch::g_PouchData->haveItems[slot];
        const wld::fld::item::ItemData* data = wld::fld::item::GetData(id.c_str());
        // statField is what the pause menu asks, too.
        if (data == nullptr || !data->statField || data->labelName == nullptr) {
            continue;
        }
        size_t i = 0;
        while (i < choices.size() && choices[i].id != id) {
            i++;
        }
        if (i < choices.size()) {
            counts[i]++;
            continue;
        }
        choices.push_back({id, slot});
        counts.push_back(1);
        rows.push_back(list_window::GetText(data->labelName));
    }
    for (size_t i = 0; i < rows.size(); i++) {
        if (counts[i] > 1) {
            const std::string count = " x" + std::to_string(counts[i]);
            rows[i].append(count.begin(), count.end());
        }
    }
    list_window::Open(list_window::GetText(rows.empty() ? "ITEM_WHEEL_NOTHING" : "ITEM_WHEEL_QUESTION"), rows, [choices](size_t row) {
        s_Choice = choices[row];
        s_IsChosen = true;
    });
}

}  // namespace

void Update() {
    if (pce_GetOption("item_wheel.items") == 0) {
        return;
    }
    const bool isAsked = (hid::g_Manager->m_PadTrigger & hid::PAD_STICK_L) != 0;
    if ((!isAsked && !s_IsChosen) || list_window::GetFreePlayer() == nullptr) {
        return;
    }
    if (!s_IsChosen) {
        OpenList();
        return;
    }
    s_IsChosen = false;
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("item_wheel/item_wheel.as");
    }
    if (s_Script.get() != nullptr) {
        list_window::TakePlayer();
        as::g_Manager->createNamedContext("item_wheel", s_Script, "void item_wheel::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

}  // namespace item_wheel
}  // namespace pce
