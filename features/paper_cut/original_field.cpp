// The original's rules of the field: enemies' eyes, what they throw, pipes, the hammer, Yoshi, and railings.
#include "encore/original_field.h"

#include <math.h>
#include <string.h>

#include "as/string.h"
#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "framework/kit.h"
#include "math/angle.h"
#include "original_calls.h"
#include "pouch/pouch.h"
#include "wld/btl/constants.h"
#include "wld/chr/chr.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/constants.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

using namespace wld;
using pce::original::Call;
using pce::original::OnCall;

// --- Enemies' eyes ---

namespace {

f32 GetDistance(const chr::Chr* a, const chr::Chr* b) {
    const math::Vec3 way = b->m_Position - a->m_Position;
    return sqrtf(way.get_x() * way.get_x() + way.get_z() * way.get_z());
}

bool IsAtHeight(const fld::npc::NpcView& view, const chr::Chr* npc, const chr::Chr* target) {
    const f32 above = target->m_Position.get_y() - npc->m_Position.get_y();
    return (view.top == 0.0f && view.bottom == 0.0f) || (view.bottom < above && above < view.top);
}

}  // namespace

bool pce_SeesLikeOriginal(const fld::npc::Npc* npc, const chr::Chr* target) {
    const f32 distance = GetDistance(npc, target);
    if (distance > npc->m_View.dist || !IsAtHeight(npc->m_View, npc, target)) {
        return false;
    }
    if (distance <= npc->m_View.dist * 0.25f) {
        return true;  // near by it notices him behind its back too
    }
    // It looks straight to the left or to the right, however it stands.
    const f32 side = target->m_Position.get_x() - npc->m_Position.get_x();
    const f32 depth = target->m_Position.get_z() - npc->m_Position.get_z();
    const bool isLeft = npc->m_Direction.isLeft();
    const f32 off = atan2f(fabsf(depth), isLeft ? -side : side) * 180.0f / math::PI;
    return off <= npc->m_View.angle * 0.5f;
}

bool pce_LosesLikeOriginal(const fld::npc::Npc* npc, const chr::Chr* target) {
    const f32 distance = GetDistance(npc, target);
    return distance > npc->m_View.dist * 0.25f && (distance > npc->m_View.dist || !IsAtHeight(npc->m_View, npc, target));
}

// --- What an enemy throws starts the battle ---

namespace {

/** The enemy that has thrown what hits Mario now: the parent of the shown thing nearest to him. */
fld::npc::Npc* FindThrower(const chr::Chr* mario) {
    const f32 NEAR = 8.0f;
    fld::npc::Npc* thrower = nullptr;
    f32 best = NEAR;
    for (chr::Chr& chr : fld::npc::g_Manager->m_ChrList) {
        auto& npc = static_cast<fld::npc::Npc&>(chr);
        auto* const parent = npc.m_IsEnemyItem ? static_cast<fld::npc::Npc*>(npc.m_Parent) : nullptr;
        const f32 distance = GetDistance(&npc, mario);
        if (parent != nullptr && parent->m_IsEnemy && distance < best) {
            best = distance;
            thrower = parent;
        }
    }
    return thrower;
}

OnCall s_Projectile(PCE_ORIGINAL_PROJECTILES, "player::DamageKnockBack", [](const Call& call) {
    if (!call.isBy("npc_action") || strcmp(call.getCallerSpace(), "npc_item") != 0) {
        return PCE_CALL_RUN;
    }
    const chr::Chr* const mario = pce::features::GetPlayer();
    fld::npc::Npc* const thrower = mario != nullptr ? FindThrower(mario) : nullptr;
    if (thrower == nullptr || thrower->m_BattleSetData.m_Group == nullptr) {
        return PCE_CALL_RUN;
    }
    fld::npc::g_Manager->entryBattle(thrower, btl::ENCOUNTTYPE_MONSTER_ATTACK, btl::FIRSTATTACK_MONSTER_ATTACK, 0);
    return PCE_CALL_LEAVE_OUT;
});

}  // namespace

// --- Pipes ---

bool pce_TakesPipe(const fld::player::Player* player) {
    static bool s_WasLetGo;
    const f32 DOWN = 0.6f;
    const bool isDown = player->m_Key.keys.stickY < -DOWN;
    // One that he comes out of doesn't take him back at once with the stick still held.
    const bool isTaken = isDown && s_WasLetGo && player->m_Flags->action == 0 && (player->m_StatusFlags & chr::STATUS_GROUND) != 0;
    s_WasLetGo = !isDown;
    return isTaken;
}

// --- Spiders ---

f32 pce_GetLostStrikeReach(const char* kind) {
    return pce_IsOriginal(PCE_ORIGINAL_SPIDERS) && kind != nullptr && strstr(kind, "パイダース") != nullptr ? 2.0f : 0.0f;
}

namespace {


// --- Rogueport's cockroaches keep their coin ---

OnCall s_Cockroach(PCE_ORIGINAL_HAMMER, "item::DisableVanish", [](const Call& call) {
    auto* const coin = call.get<fld::item::ItemHandle*>(0);
    if (call.isBy("action") && coin != nullptr && coin->get() != nullptr && strcmp(coin->get()->m_Data->id, "ITEM_USE_COIN") == 0 &&
        strstr(coin->get()->m_Name, "_item") != nullptr) {
        coin->get()->m_StatusFlags |= chr::STATUS_REMOVABLE;
    }
    return PCE_CALL_RUN;
});

// --- Koops' shell has no mark on the ground ---

void HideKoopsMark() {
    if (!pce_IsOriginal(PCE_ORIGINAL_KOOPS_AIM) || fld::mobj::g_Manager == nullptr) {
        return;
    }
    for (chr::Chr& chr : fld::mobj::g_Manager->m_ChrList) {
        if (strcmp(chr.m_Name, "Mobj_NOKTMarker") == 0) {
            chr.hide();
        }
    }
}

// --- A blue or red spring throws Mario off Yoshi ---

OnCall s_Spring(PCE_ORIGINAL_YOSHI, "player::IsYoshiRide", [](const Call& call) {
    return strstr(call.getCaller(), "__inline_mobj_JumpStand") != nullptr ? call.answer(false) : PCE_CALL_RUN;
});

// --- Railings can't be jumped over ---

/** Over a railing of Creepy Steeple there is a wall in the original, up to the roof. */
void KeepBehindRailings() {
    const f32 DROP = 3.0f;  // a floor so much lower isn't one that a step leads to
    static f32 s_Floor;
    static math::Vec3 s_Last;
    static bool s_IsKnown;
    fld::player::Player* const mario = pce::features::GetPlayer();
    const char* const map = pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName.c_str() : "";
    if (!pce_IsOriginal(PCE_ORIGINAL_LEDGES) || mario == nullptr || fld::g_IsInBattle || (strcmp(map, "jin_00") != 0 && strcmp(map, "jin_04") != 0)) {
        s_IsKnown = false;
        return;
    }
    const math::Vec3 now = mario->m_Position;
    if ((mario->m_StatusFlags & chr::STATUS_GROUND) != 0) {
        s_Floor = now.get_y();
    } else if (s_IsKnown && now.get_y() > s_Floor - DROP) {
        // The railing, looked for a little above the floor that he jumped from.
        const f32 RAIL = 1.0f;
        const math::Vec3 from(s_Last.get_x(), s_Floor + RAIL, s_Last.get_z());
        const math::Vec3 way(now.get_x() - s_Last.get_x(), 0.0f, now.get_z() - s_Last.get_z());
        const f32 length = way.Length();
        CollisionResult rail, floor;
        if (length > 0.001f && length < 5.0f) {
            const math::Vec3 to = from + way * ((length + mario->m_HitWidth * 0.5f) / length);
            const bool isRail = g_CollisionScene->checkSegment(&rail, CollisionSegment(from, to), nullptr, fld::COL_FLAG_IGNORE_NPC_MASK);
            const bool isFloor = isRail && g_CollisionScene->checkSegment(&floor, CollisionSegment(to, to - math::Vec3(0.0f, RAIL + DROP, 0.0f)), nullptr,
                                                                          fld::COL_FLAG_IGNORE_NPC_MASK);
            if (isRail && !isFloor) {
                mario->m_Position = math::Vec3(s_Last.get_x(), now.get_y(), s_Last.get_z());
                mario->markPositionChanged();
            }
        }
    }
    s_Last = mario->m_Position;
    s_IsKnown = true;
}

pce::features::EachFrame s_Frame([] {
    HideKoopsMark();
    KeepBehindRailings();
});

}  // namespace
