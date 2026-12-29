#include "story_extras/clear_spot.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "wld/chr/chr.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace people {
namespace {

// How near he may stand to each kind of thing, as in Paper Cut (world_npc_clear_pc.c). What is farther above or below doesn't count.
const f32 EXIT = 13.0f, DOOR = 9.0f, PERSON = 7.0f, OBJECT = 7.0f, ITEM = 5.0f, HEIGHT = 8.0f;

/** What is too near, "" for nothing. */
std::string FindNear(const math::Vec3& spot, const char* self) {
    const auto isNear = [&spot](f32 x, f32 y, f32 z, f32 limit) {
        return fabsf(y - spot.get_y()) < HEIGHT && hypotf(x - spot.get_x(), z - spot.get_z()) < limit;
    };
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    if (wld::fld::maplink::Manager* const links = field->m_MaplinkManager) {
        for (u32 i = 0; i < static_cast<u32>(links->m_Count); i++) {
            f32 x, y, z;
            wld::fld::maplink::LinkNode* const link = links->m_Links[i];
            if (link == nullptr || link->getType() == wld::fld::maplink::LINK_TYPE_SAVE) {
                continue;  // (the place where Mario came in after a load is no way out)
            }
            // One that has no shape at all, as a warp's, would end the game: getPos compares its names.
            if (link->getType() != wld::fld::maplink::LINK_TYPE_DOOR && link->locateOrNull() == nullptr &&
                (link->enterLocateOrNull() == nullptr || strcmp(link->enterLocateOrNull(), "none") == 0)) {
                continue;
            }
            if (links->getPos(static_cast<s32>(i), x, y, z, true) && isNear(x, y, z, EXIT)) {
                return std::string("the way out ") + links->m_Links[i]->nameOrNull();
            }
        }
    }
    const auto look = [&](auto* manager, f32 limit, bool isObject) -> std::string {
        if (manager == nullptr) {
            return "";
        }
        for (wld::chr::Chr& chr : manager->m_ChrList) {
            // Of the objects only those that Mario can do something with; grass and lamps are in nobody's way.
            if (chr.m_ExistState == wld::chr::EXIST_STATE_REMOVED || !chr.isVisible() || strcmp(chr.m_Name, self) == 0 ||
                (isObject && chr.m_Access == nullptr)) {
                continue;
            }
            const bool isDoor = isObject && strstr(chr.m_Name, "Door") != nullptr;
            if (isNear(chr.m_Position.get_x(), chr.m_Position.get_y(), chr.m_Position.get_z(), isDoor ? DOOR : limit)) {
                return chr.m_Name;
            }
        }
        return "";
    };
    std::string near = look(field->m_NpcManager, PERSON, false);
    near = near.empty() ? look(field->m_MobjManager, OBJECT, true) : near;
    return near.empty() ? look(field->m_ItemManager, ITEM, false) : near;
}

/** Whether one can walk from the one to the other: no wall between them, and the floor goes on. */
bool IsOpenFloor(const math::Vec3& from, math::Vec3* to) {
    CollisionResult hit;
    const math::Vec3 waist(0.0f, 2.0f, 0.0f);
    if (g_CollisionScene->checkSegment(&hit, CollisionSegment(from + waist, *to + waist), nullptr, 0) ||
        !g_CollisionScene->checkFloor(CollisionSegment(*to + math::Vec3(0.0f, 2.0f, 0.0f), *to - math::Vec3(0.0f, 2.0f, 0.0f)), &hit)) {
        return false;
    }
    to->set_y(hit.m_Hit.m_Pos.get_y());
    return true;
}

}  // namespace

math::Vec3 FindClearSpot(const math::Vec3& spot, const char* self) {
    const std::string near = g_CollisionScene != nullptr ? FindNear(spot, self) : "";
    if (near.empty()) {
        return spot;
    }
    const f32 STEP = 2.0f;
    const int RINGS = 12, DIRECTIONS = 16;
    for (int ring = 1; ring <= RINGS; ring++) {
        for (int direction = 0; direction < DIRECTIONS; direction++) {
            const f32 angle = static_cast<f32>(direction) * 6.2831853f / static_cast<f32>(DIRECTIONS), radius = static_cast<f32>(ring) * STEP;
            math::Vec3 other(spot.get_x() + cosf(angle) * radius, spot.get_y(), spot.get_z() + sinf(angle) * radius);
            if (IsOpenFloor(spot, &other) && FindNear(other, self).empty()) {
                fprintf(stderr, "[people] %s: %s is near, so he stands at %.1f %.1f %.1f\n", self, near.c_str(), other.get_x(), other.get_y(),
                        other.get_z());
                return other;
            }
        }
    }
    fprintf(stderr, "[people] %s: %s is near, and no other spot is free\n", self, near.c_str());
    return spot;
}

}  // namespace people
}  // namespace pce
