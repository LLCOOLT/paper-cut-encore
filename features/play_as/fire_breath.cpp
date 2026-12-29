// Bowser's Fire Breath, in his hammer list while he is the pick: every enemy on the ground, by the hammer's rank, and it may
// burn. Numbers and price are the GameCube version's.
#include <stdio.h>

#include "../framework/kit.h"
#include "eft/manager.h"
#include "encore/features.h"
#include "encore/first_breath.h"
#include "battle_fire.h"
#include "flame_colour.h"
#include "fire_breath.h"
#include "own_moves.h"
#include "pouch/pouch.h"
#include "port/luigi.h"
#include "snd/fade.h"
#include "snd/handle_ptr.h"
#include "snd/voice.h"
#include "wld/btl/battle.h"
#include "wld/btl/effect.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/ui/ui.h"

namespace {

using namespace pce::own_moves;
using namespace wld::btl;
namespace bui = ::wld::btl::ui;

effect::EffectHandle s_Flame;
snd::VoiceHandle s_Roar;

void Prepare(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    hit->m_RawPower[0] += unit->m_BadgeHammerOnly;
    hit->m_FireRate = 30;
    hit->m_FireTurn = 2;
}

bool s_IsOut = false;

void EndFlame() {
    s_IsOut = false;
    if (effect::Effect* flame = s_Flame.get()) {
        if (flame->m_Handle.isValid()) {
            eft::g_Manager->fadeEffect(flame->m_Handle.m_Effect);
        }
    }
    s_Flame = effect::EffectHandle();
    if (s_Roar.isValid()) {
        s_Roar.Get<snd::Voice>()->Stop(snd::Fade(0.0f), false);
    }
    s_Roar = snd::VoiceHandle();
}

void ShowBreath(BTLUNIT* unit, const Move& move, s32 step) {
    if (step == STEP_COMMAND) {
        // Mario's swing: looks.cpp shows Bowser's breath for it. The poses' names are the GameCube version's, unproven here.
        unit->changePose("M_H_1A");
    } else if (step == STEP_ATTACK) {
        unit->changePose("M_H_1C");
        // The flame of his own stages. It blows to the left by itself: he looks that way there.
        const math::Vec3 mouth(unit->m_Position.get_x() + 32.0f, unit->m_Position.get_y() + 0.6f * unit->m_Height,
                               unit->m_Position.get_z() + 1.0f);
        s_Flame = effect::Entry(g_BattleWork->m_EffectManager, "own_flame", pce::hero_moves::FLAME, mouth * bui::g_DispScale, 1.0f,
                                math::Vec3(0.0f, 180.0f, 0.0f));
        if (effect::Effect* flame = s_Flame.get()) {
            if (flame->m_Handle.isValid()) {
                pce::hero_moves::ColourFlame(flame->m_Handle.m_Effect, static_cast<s32>(pouch::g_PouchData->getHammerLv()));
            }
        }
        s_IsOut = true;
        unit->playSe("V_KPA_Fire", 0.0f, 1.0f, 1.0f);
        s_Roar = unit->playSe("SE_KPA_Fire_lp", 0.0f, 1.0f, 1.0f);
    } else if (step == STEP_STYLISH) {
        unit->changePose("M_V_2");  // his fist up
    } else if (step == STEP_END) {
        EndFlame();
    }
}

const Move kMoves[] = {
    {"PLAY_AS_FIRE_BREATH", "PLAY_AS_FIRE_BREATH_ABOUT", "PLAY_AS_FIRE_BREATH_HELP", "MARIO_WEAPON_NORMAL_HAMMER", 0, 4, HOLD,
     REACH_GROUND, WAY_NEAR, {{1, 2}, {2, 3}, {3, 4}}, {1, 1, 1}, data::WEAPON_ELEMENT_FIRE,
     data::WEAPON_SPECIAL_FLAG_UNGUARDABLE, 0x7ff, nullptr, Prepare, nullptr, 0, 0, 24, nullptr, 15},
};

struct Set : MoveSet {
    Set() : MoveSet(seq::ACTCLASS_HAMMER, -1, [] { return portPlayAs() == PORT_PLAY_AS_BOWSER; }, "MARIO_WEAPON_NORMAL_HAMMER", kMoves, 1) {
        look = ShowBreath;
    }
};
Set s_Set;

}  // namespace

bool pce::own_moves::IsBreathOut() { return s_IsOut; }

data::WEAPON* pce_FirstBreath(const BTLUNIT* attacker, data::WEAPON* weapon) {
    if (weapon == nullptr || attacker == nullptr || g_BattleWork == nullptr || attacker->m_KindId != UNITKIND_MARIO ||
        g_BattleWork->m_SeqStage != BATTLE_STAGE_FIRST_ACT || (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_HAMMER) == 0 ||
        portPlayAs() != PORT_PLAY_AS_BOWSER) {
        return weapon;
    }
    static WEAPON s_Breath;
    s_Breath = *weapon;
    s_Breath.m_Element = data::WEAPON_ELEMENT_FIRE;
    s_Breath.m_FireRate = 100;
    s_Breath.m_FireTurn = 2;
    s_Breath.m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_UNGUARDABLE;
    fprintf(stderr, "[play as] Bowser strikes first with his breath\n");
    return &s_Breath;
}
