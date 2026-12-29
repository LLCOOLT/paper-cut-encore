// An item that must not be lost comes back where it appeared (Paper Cut's src/driver/itemdrv.c, itemKeepCheck). In this
// game one that sinks in deep water is taken away, and one that finds no floor falls for ever.
#include "encore/field_items.h"

#include <stdio.h>

#include <map>
#include <mutex>

#include "wld/chr/chr.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/state.h"

namespace {

using wld::fld::item::Item;
namespace item = wld::fld::item;

const f32 OUT_OF_ROOM = 200.0f;  // so far under the place where it appeared there is no floor to come

std::map<const Item*, math::Vec3> s_Places;  // an item that comes later in the same memory has its own
std::mutex s_Mutex;

math::Vec3 GetPlace(const Item* one) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto place = s_Places.find(one);
    return place != s_Places.end() ? place->second : one->m_Position;
}

bool IsKept(const Item* one) {
    const s32 kind = one->m_Data->kind;
    return !one->m_GetFlag.empty() || (kind >= item::ITEM_KIND_KEY_NORMAL && kind <= item::ITEM_KIND_KEY_STARSTONE) ||
           (kind >= item::ITEM_KIND_BADGE_JUMP && kind <= item::ITEM_KIND_BADGE_OTHER);
}

}  // namespace

void pce_NoteItemPlace(const Item* one) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Places[one] = one->m_Position;
}

bool pce_KeepFallenItem(Item* one) {
    if (one->m_Data == nullptr || one->m_GetItem || !IsKept(one)) {
        return false;
    }
    fprintf(stderr, "[item] %s went out of reach: back where it appeared\n", one->m_Data->id);
    const math::Vec3 place = GetPlace(one);
    one->setPos(place.get_x(), place.get_y(), place.get_z());
    one->m_MoveSpeed = 0.0f;
    one->m_StatusFlags &= ~(wld::chr::STATUS_JUMP | wld::chr::STATUS_FALL | wld::chr::STATUS_NO_TOUCH);
    // It floats there: with a look at the floor it would fall into the same water again.
    one->m_CheckWaitFall = false;
    one->m_VanishType = item::VANISH_TYPE_NONE;
    one->changeState(item::ITEM_STATE_WAIT);
    return true;
}

void pce_KeepLostItem(Item* one) {
    if ((one->m_StatusFlags & (wld::chr::STATUS_JUMP | wld::chr::STATUS_FALL)) != 0 &&
        GetPlace(one).get_y() - one->m_Position.get_y() > OUT_OF_ROOM) {
        pce_KeepFallenItem(one);
    }
}
