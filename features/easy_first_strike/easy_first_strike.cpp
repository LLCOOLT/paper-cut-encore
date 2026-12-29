// Easier First Strikes. For the hammer each enemy's own box for hammer hits is wider (npc.cpp adds the reach as the enemy
// is set up). For the stomp Mario's box is wider while he falls beside an enemy. Neither changes where walls stop him.
#include <math.h>

#include "adventure_core/core.h"
#include "encore/adventure.h"
#include "math/vector.h"
#include "paper_cut/fights_rules.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace {

using namespace wld::fld;

// 8 units of the GameCube version. Assumed: a unit of this version is ten of that one (its hammer reaches a third as many
// tens, its characters are as many tens smaller).
const f32 REACH = 0.8f;

/** Mario falls and would land just beside an enemy that is below him. */
bool IsBesideEnemy(const player::Player& mario) {
    for (npc::Npc* npc : npc::g_Manager->getNpcList()) {
        if (!npc->m_IsEnemy || !npc->isVisible()) {
            continue;
        }
        const f32 x = mario.m_Position.get_x() - npc->m_Position.get_x();
        const f32 y = mario.m_Position.get_y() - npc->m_Position.get_y();
        const f32 z = mario.m_Position.get_z() - npc->m_Position.get_z();
        const f32 reach = (mario.m_Style->m_HitSize.get_x() + npc->m_HitWidth) * 0.5f + REACH;
        // Not from the ground beside it: his feet are above its middle, and he is about to pass its head.
        if (x * x + z * z < reach * reach && y > npc->m_HitHeight * 0.5f && y < npc->m_HitHeight * 2.0f) {
            return true;
        }
    }
    return false;
}

void Update() {
    // Mario's box before it was made wider, and the width it was given.
    static math::Vec3 s_Size(0.0f, 0.0f, 0.0f);
    static f32 s_Wide = 0.0f;
    if (!pce::adventure::IsInGame() || player::g_Manager == nullptr || npc::g_Manager == nullptr) {
        s_Wide = 0.0f;
        return;
    }
    player::Player* mario = player::g_Manager->find("mario");
    if (mario == nullptr || mario->m_Style == nullptr) {
        s_Wide = 0.0f;
        return;
    }
    const bool isStomp = pce::fights::GetRule("easy_first_strike") != 0 && !g_Manager->isBattle() && !mario->m_Koopa2D &&
                         (mario->m_StatusFlags & wld::chr::STATUS_FALL) != 0 && !mario->isPlaneModeAll() && !mario->isYoshiRide() &&
                         IsBesideEnemy(*mario);
    const bool isWide = s_Wide != 0.0f && mario->m_HitWidth == s_Wide;
    if (isStomp && !isWide) {
        s_Size = math::Vec3(mario->m_HitWidth, mario->m_HitHeight, mario->m_HitDepth);
        s_Wide = mario->m_HitWidth + REACH * 2.0f;
        mario->setHitSize(math::Vec3(s_Wide, mario->m_HitHeight, mario->m_HitDepth + REACH * 2.0f));
    } else if (!isStomp) {
        // A size the game has given him meanwhile stays.
        if (isWide) {
            mario->setHitSize(s_Size);
        }
        s_Wide = 0.0f;
    }
}
pce::adventure::FrameFunction s_Update(Update);

}  // namespace

f32 pce_GetFirstStrikeReach() { return pce::fights::GetRule("easy_first_strike") != 0 ? REACH : 0.0f; }
