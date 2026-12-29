#include "item_icon.h"

#include "gfx/models/default_obj.h"
#include "ui/manager.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace game_ui {

bool PutItemOnIcon(::gfx::models::DefaultObj* icon, const char* item) {
    const wld::fld::item::ItemData* const data = item != nullptr ? wld::fld::data::GetItemData(item) : nullptr;
    if (data == nullptr || data->icon == nullptr || ui::g_Manager == nullptr) {
        return false;
    }
    // (as the game does it on the rows of its own lists, select_window.cpp)
    ui::g_Manager->setIconTexture(icon->getG3dModel(), "Cmn_Dummy_AM", ui::g_Manager->getIconTextureName(data->icon, false));
    return true;
}

}  // namespace game_ui
}  // namespace pce
