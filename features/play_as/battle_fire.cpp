// Mario's hammer goes on out of sight, with its hits, rules, Action Commands and times. Only what is seen and heard is Bowser's: the
// wind-up is his breath drawn in, the blow a short jet of flame; a thrown hammer is a ball of fire; and the blows on the ground
// (Quake Hammer, Mega Quake, Fire Drive) are a leap and a stomp.
#include "battle_fire.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "../framework/kit.h"
#include "eft/manager.h"
#include "encore/play_as.h"
#include "fire_breath.h"
#include "flame_colour.h"
#include "nn/g3d/g3d_SkeletonObj.h"
#include "own_moves.h"
#include "gfx/models/default_obj.h"
#include "pouch/pouch.h"
#include "snd/fade.h"
#include "snd/handle_ptr.h"
#include "snd/voice.h"
#include "sys/system.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/work.h"

namespace pce {
namespace hero_moves {
namespace {

using namespace wld::btl;

const f32 JET_COUNTS = 26.0f;                // of 1/60 second
const f32 MOUTH_AHEAD = 32.0f, MOUTH_UP = 0.6f;  // in the battle's lengths; of his height
const f32 LEAP = 3.6f;                       // how high he is drawn above his place

eft::Handle s_Jet, s_Ball;
snd::VoiceHandle s_Roar;
u32 s_JetFrame = 0, s_BallFrame = 0;  // the last frame in which each was wanted
u32 s_BlowStart = 0, s_BlowFrame = 0;

s32 GetRank() { return std::clamp<s32>(static_cast<s32>(pouch::g_PouchData->getHammerLv()), 1, 3); }

void End(eft::Handle* flame) {
    if (flame->isValid()) {
        eft::g_Manager->fadeEffect(flame->m_Effect);
    }
    *flame = eft::Handle();
}

void EndRoar() {
    if (s_Roar.isValid()) {
        s_Roar.Get<snd::Voice>()->Stop(snd::Fade(0.0f), false);
    }
    s_Roar = snd::VoiceHandle();
}

/** The chosen hammer move's name, or "". */
const char* GetMoveName() {
    CommandWork* const command = g_BattleWork != nullptr ? g_BattleWork->m_Command : nullptr;
    const s32 index = command != nullptr ? command->m_HammerCursor.m_Index : -1;
    if (index < 0 || index >= static_cast<s32>(sizeof(command->m_Weapons) / sizeof(command->m_Weapons[0]))) {
        return "";
    }
    const data::WEAPON* const weapon = command->m_Weapons[index].m_Weapon;
    return weapon != nullptr && weapon->m_Name != nullptr ? weapon->m_Name : "";
}

/** The chosen move is one that strikes the ground. */
bool IsStomp() {
    const char* const name = GetMoveName();
    return strstr(name, "JISHIN") != nullptr || strstr(name, "FIRE_NAGURI") != nullptr;
}

/** How much further back than Mario he is drawn, in the battle's lengths. */
f32 GetRoom() {
    const f32 ROOM = 45.0f, WAY = 80.0f;  // it is all there after so much of the way up
    unit::BTLUNIT* const mario = g_BattleWork != nullptr ? BattleGetMarioPtr(g_BattleWork) : nullptr;
    if (mario == nullptr || g_BattleWork->m_Command == nullptr || g_BattleWork->m_Command->m_ActKind != seq::ACTCLASS_HAMMER ||
        own_moves::IsPlaying() || IsStomp()) {
        return 0.0f;
    }
    return ROOM * std::clamp((mario->m_Position.get_x() - mario->m_HomePosition.get_x()) / WAY, 0.0f, 1.0f);
}

/** For pce_Look::hop, whose steps are larger above 1 (looks.cpp). */
u8 ToHop(f32 height) {
    return static_cast<u8>(std::clamp(height <= 1.0f ? height * 100.0f : 100.0f + (height - 1.0f) / 0.03f, 0.0f, 255.0f));
}

/** Since how many counts the blow has been going on. */
f32 GetBlowTime() {
    const u32 now = sys::g_Counter;
    if (now - s_BlowFrame > 1) {
        s_BlowStart = now;
    }
    s_BlowFrame = now;
    return static_cast<f32>(now - s_BlowStart);
}

/** The blow of a stomp: he falls, lands, and stands up. */
Act GetFall(f32 time) {
    const f32 FALL = 5.0f, LAND = 14.0f, RISE = 26.0f;
    if (time < FALL) {
        return {"AttackB3", -1.0f, ToHop(LEAP * (1.0f - time / FALL))};
    }
    return time < LAND ? Act{"AttackB4", (time - FALL) / (LAND - FALL), 0} : Act{"AttackB5", std::min((time - LAND) / (RISE - LAND), 1.0f), 0};
}

Act GetLeap(f32 share) {
    const f32 SQUAT = 0.35f;
    if (share < SQUAT) {
        return {"AttackB1", share / SQUAT, 0};
    }
    const f32 up = (share - SQUAT) / (1.0f - SQUAT);
    return {"AttackB2", up, ToHop(LEAP * (1.0f - (1.0f - up) * (1.0f - up)))};
}

Act GetHang() { return {"AttackB3", -1.0f, ToHop(LEAP + 0.12f * sinf(sys::g_Counter * 0.15f))}; }

/** Since how many counts he has been winding up for the whirl. */
f32 GetWindTime() {
    static u32 s_Start = 0, s_Last = 0;
    const u32 now = sys::g_Counter;
    if (now - s_Last > 1) {
        s_Start = now;
    }
    s_Last = now;
    return static_cast<f32>(now - s_Start);
}

void StartJet() {
    unit::BTLUNIT* const mario = g_BattleWork != nullptr ? BattleGetMarioPtr(g_BattleWork) : nullptr;
    if (mario == nullptr) {
        return;
    }
    const math::Vec3 mouth(mario->m_Position.get_x() - GetRoom() + MOUTH_AHEAD, mario->m_Position.get_y() + MOUTH_UP * mario->m_Height,
                           mario->m_Position.get_z() + 1.0f);
    s_Jet = eft::g_Manager->entry(FLAME, mouth * wld::btl::ui::g_DispScale, math::Vec3(0.0f, 180.0f, 0.0f), 1.0f, false);
    ColourFlame(s_Jet.m_Effect, GetRank());
    mario->playSe("V_KPA_Fire", 0.0f, 1.0f, 1.0f);
    s_Roar = mario->playSe("SE_KPA_Fire_lp", 0.0f, 1.0f, 1.0f);
}

/** The blow: his lunge, the flame for `jet` counts, his mouth shut again. */
Act Breathe(f32 jet) {
    const f32 LUNGE = 5.0f, CLOSE = 12.0f, time = GetBlowTime();
    if (time < LUNGE) {
        return {"AttackA2", time / LUNGE, 0};
    }
    if (time < LUNGE + jet) {
        // His own move has a flame that is all its own.
        if (!own_moves::IsBreathOut()) {
            if (sys::g_Counter - s_JetFrame > 1) {
                StartJet();
            }
            s_JetFrame = sys::g_Counter;
        }
        return {"AttackA3", -1.0f, 0};
    }
    return {"AttackA4", std::min((time - LUNGE - jet) / CLOSE, 1.0f), 0};
}

void Update() {
    const u32 now = sys::g_Counter;
    const bool isBattle = g_BattleWork != nullptr && features::IsInGame() && pouch::g_PouchData->inBattle;
    if (!isBattle) {
        // (The effects go with the battle.)
        s_Jet = s_Ball = eft::Handle();
        EndRoar();
        return;
    }
    if (s_Jet.isValid() || s_Ball.isValid() || own_moves::IsBreathOut()) {
        HoldFlameColour();
    }
    if (now - s_JetFrame > 1 && (s_Jet.isValid() || s_Roar.isValid())) {
        End(&s_Jet);
        EndRoar();
    }
    if (now - s_BallFrame > 1 && s_Ball.isValid()) {
        End(&s_Ball);
    }
}
features::EachFrame s_Update(Update);

}  // namespace

Act GetBattleAct(const char* clip, f32 frame, f32 length, const char* spin) {
    if (spin != nullptr && spin[0] != '\0') {
        // The wind-up, its hold and the whirl are poses of their own, ..A, ..B and ..C. He doesn't turn.
        const char phase = spin[strlen(spin) - 1];
        Act act = phase == 'C' ? Breathe(JET_COUNTS) : Act{"AttackA1", std::min(GetWindTime() / 20.0f, 1.0f), 0};
        act.hop = PCE_LOOK_STRAIGHT;
        return act;
    }
    const f32 share = length > 0.0f ? std::clamp(frame / length, 0.0f, 1.0f) : 1.0f;
    const char part = clip[0] != '\0' ? clip[strlen(clip) - 1] : '\0';
    if (strncmp(clip, "HammerShake", 11) == 0) {
        return strcmp(clip, "HammerShakeA2") == 0 ? Act() : GetFall(GetBlowTime());
    }
    const bool isFire = strncmp(clip, "HammerFire", 10) == 0;
    if (isFire || (strncmp(clip, "HammerSwing", 11) == 0 && IsStomp())) {
        return part == '1' ? GetLeap(share) : part == '2' ? GetHang() : GetFall(GetBlowTime());
    }
    const bool isThrow = strncmp(clip, "HammerThrow", 11) == 0;
    if (strncmp(clip, "HammerSwing", 11) != 0 && !isThrow) {
        return Act();
    }
    if (!isThrow && part != '3') {
        return {"AttackA1", part == '1' ? share : 1.0f, 0};
    }
    return Breathe(isThrow ? 12.0f : JET_COUNTS);
}

u8 GetStandBack() {
    const f32 back = GetRoom() * wld::btl::ui::g_DispScale * PCE_LOOK_BACK_STEPS;
    return back >= 1.0f ? static_cast<u8>(PCE_LOOK_BACK + std::min(back, 127.0f)) : 0;
}

void ShowFireball(const ::gfx::models::DefaultObj& hammer) {
    const auto* const worlds = hammer.m_G3dModel.GetSkeleton()->GetWorldMtxArray();
    if (worlds == nullptr) {
        return;
    }
    const math::Vec3 place(worlds[0]._m.val[3][0], worlds[0]._m.val[3][1] + 1.4f, worlds[0]._m.val[3][2]);
    if (!s_Ball.isValid() || sys::g_Counter - s_BallFrame > 1) {
        End(&s_Ball);
        // It blows to the left by itself, and flies to the right: its stream trails behind.
        s_Ball = eft::g_Manager->entry(FLAME, place, math::Vec3(0.0f, 0.0f, 0.0f), 0.55f, true);
        ColourFlame(s_Ball.m_Effect, GetRank());
    } else {
        s_Ball.m_Effect->setTranslate(place);
    }
    s_BallFrame = sys::g_Counter;
}

}  // namespace hero_moves
}  // namespace pce
