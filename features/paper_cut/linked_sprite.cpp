#include "linked_sprite.h"

#include "linked_time.h"
#include "wld/base/model.h"
#include "wld/btl/battle.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"

namespace linked {

wld::base::Model* GetBody(wld::btl::unit::BTLUNIT* unit) {
    wld::btl::unit::UNITPARTS* const part = unit != nullptr ? unit->findBodyParts() : nullptr;
    wld::btl::unit::Model* const model = part != nullptr ? part->m_Model.get() : nullptr;
    return model != nullptr ? model->m_ModelLoads.m_Model.get() : nullptr;
}

void Sprite::Update(wld::base::Model* character, int sprite, int row, int palette) {
    const Pm64Sprite* const source = character != nullptr && sprite >= 0 && portPm64Linked() != PM64_NONE ? portPm64NpcSprite(sprite) : nullptr;
    if (source == nullptr || row < 0 || row >= portPm64SpriteAnimCount(source)) {
        m_Sprite = -1;
        m_StandIn.Update(character, nullptr);
        return;
    }
    if (m_Sprite != sprite || m_Row != row || m_Generation != portPm64Generation()) {
        m_Sprite = sprite;
        m_Row = row;
        m_Generation = portPm64Generation();
        portPm64AnimStart(&m_Anim, source, row);
    } else {
        portPm64AnimStep(&m_Anim, GetTimeStep());
    }
    if (palette < 0) {
        m_StandIn.Update(character, GetSpritePicture(m_Anim, true));
        return;
    }
    Pm64Anim colored = m_Anim;
    for (int i = 0; i < colored.count; i++) {
        colored.part[i].palette = colored.part[i].palette < 0 ? palette : colored.part[i].palette;
    }
    m_StandIn.Update(character, GetSpritePicture(colored, true));
}

}  // namespace linked
