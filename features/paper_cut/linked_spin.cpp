// What Paper Mario 64 adds to the Spin Dash (features/spin_dash) with the player's ROM linked: its sounds, its animations in
// Mario's look of that game, and its badges in battle. With Spin Attack on, the enemy he spins into is struck first; with Dizzy
// Attack it is dizzy for three turns, and doesn't strike first itself. A plain spin is a plain touch, as in that game.
#include "linked_spin.h"

#include <stdio.h>

#include "framework/kit.h"
#include "linked_items.h"
#include "linked_members.h"
#include "linked_time.h"
#include "port/pm64_media.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/player/player.h"

namespace linked {
namespace {

using namespace pce;
using wld::btl::g_BattleWork;

const float TOUCH_FRAMES = 8.0f;  // the battle begins so soon after the touch, before the field stops
const int DIZZY_TURNS = 3;

bool IsWorn(int number) {
    for (int i = 0; i < portPm64BadgeCount(); i++) {
        if (portPm64BadgeId(i) == number) {
            return CountWornBadge(i) > 0;
        }
    }
    return false;
}

float s_Since = 1000.0f;  // frames that Mario could walk in since he last spun
bool s_IsAttack = false, s_IsDizzy = false;
bool s_WasBattle = false;

/** The battle has just begun, with its enemies there, and nobody has struck yet. */
void BeginBattle() {
    wld::btl::FieldBattleInfo* const info = g_BattleWork->m_FieldBattleInfo;
    if (info == nullptr || s_Since > TOUCH_FRAMES || (!s_IsAttack && !s_IsDizzy)) {
        return;
    }
    if (s_IsAttack) {
        info->m_FirstAttack = pouch::g_PouchData->hammerLv > 0 ? wld::btl::FIRSTATTACK_MARIO_KAITEN_HAMMER : wld::btl::FIRSTATTACK_MARIO_NORMAL_JUMP;
    } else {
        info->m_FirstAttack = wld::btl::FIRSTATTACK_NOTHING;
    }
    if (s_IsDizzy) {
        // The one in front, as long as his kind can be made dizzy.
        wld::btl::unit::BTLUNIT* front = nullptr;
        for (wld::btl::unit::BTLUNIT* unit : g_BattleWork->m_Units) {
            if (unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_Hp > 0 &&
                (front == nullptr || unit->m_HomePosition.get_x() < front->m_HomePosition.get_x())) {
                front = unit;
            }
        }
        if (front != nullptr && (front->m_Regist == nullptr || front->m_Regist->m_Values[wld::btl::data::REGIST_GURUGURU] != 0)) {
            front->setStatus(wld::btl::STATUS_GURUGURU, DIZZY_TURNS, 1);
        }
    }
    fprintf(stderr, "[spin] into the enemy:%s%s\n", s_IsAttack ? " Spin Attack" : "", s_IsDizzy ? " Dizzy Attack" : "");
}

features::EachFrame s_Frame([] {
    const bool isBattle = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (isBattle && !s_WasBattle && pouch::g_PouchData != nullptr) {
        BeginBattle();
        s_Since = 1000.0f;
    }
    s_WasBattle = isBattle;
    if (!isBattle && IsSpinning()) {
        s_Since = 0.0f;
        s_IsAttack = IsWorn(PORT_PM64_BADGE_SPIN_ATTACK);
        s_IsDizzy = IsWorn(PORT_PM64_BADGE_DIZZY_ATTACK);
    } else if (!isBattle && features::IsFieldFree()) {
        s_Since += GetTimeStep();
    }
});

}  // namespace

bool IsSpinning() {
    if (GetSetting("pm64_spin", 0, 0, 1) == 0 || !features::IsInGame()) {
        return false;
    }
    // (the dash holds one of its two poses and turns him by the second angle: nothing else does both)
    wld::fld::player::Player* const player = features::GetPlayer();
    if (player == nullptr || !player->m_UsePushAnime) {
        return false;
    }
    const std::string& pose = player->m_ModelLoads.m_AnimeNames[0];
    return pose == "M_P_2" || pose == "ジャンプ";
}

bool HasSpeedySpin() { return IsWorn(PORT_PM64_BADGE_SPEEDY_SPIN); }

int GetSpinRow() {
    return IsWorn(PORT_PM64_BADGE_SPIN_ATTACK)   ? PM64_MARIO1_SPIN_FASTEST
           : IsWorn(PORT_PM64_BADGE_SPEEDY_SPIN) ? PM64_MARIO1_SPIN_FAST
                                                 : PM64_MARIO1_SPIN;
}

const char* GetSpinSound() {
    const bool isSpeedy = IsWorn(PORT_PM64_BADGE_SPEEDY_SPIN), isAttack = IsWorn(PORT_PM64_BADGE_SPIN_ATTACK);
    return isSpeedy && isAttack ? "SOUND_DASH_TURN_HIT" : isAttack ? "SOUND_MARIO_TURN_HIT" : isSpeedy ? "SOUND_DASH_TURN" : "SOUND_MARIO_TURN";
}

}  // namespace linked
