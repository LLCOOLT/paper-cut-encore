// Bowser's fire on the field. With Bowser as the pick his swing of the hammer is a breath of fire. It is the game's own swing
// underneath, so that switches, blocks, trees and everything else that waits for a hammer give way to it as to Mario's; what a
// hammer makes besides, the whoosh, the thud, the dust and the shaking ground, is left out. The flame reaches farther than
// the hammer, but only for enemies. It grows with the hammer that he has. While B stays down and the stick is at rest the
// breath goes on, as in his own chapters; the stick ends it, and with a better hammer turns into the Spin Hammer.
//
// Times are counts of 1/60 second, lengths a tenth of the GameCube version's.
#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "../framework/kit.h"
#include "../framework/ready.h"
#include "eft/manager.h"
#include "encore/hero_moves.h"
#include "battle_fire.h"
#include "flame_colour.h"
#include "hero_moves.h"
#include "hid/manager.h"
#include "math/angle.h"
#include "port/luigi.h"
#include "pouch/pouch.h"
#include "snd/fade.h"
#include "snd/handle_ptr.h"
#include "snd/voice.h"
#include "wld/base/model.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

namespace {

using namespace wld::fld::player;

// The swing by its counts: he breathes in, throws his head forward, breathes, and closes his mouth.
const f32 LUNGE = 6.0f, BREATH = 10.0f, CLOSE = 18.0f, END = 21.0f;
const f32 FLAME = 8.0f;   // the flame comes out
const f32 HOLD = 14.0f;   // from here the breath can go on
const f32 LOOP = 12.0f;   // one round of the breath's pose

const f32 MOUTH_AHEAD = 2.8f, MOUTH_UP = 2.4f;
// Parts of the flame along its way, low enough for a Goomba. Each strikes once the flame has got there.
const s32 POINTS = 3;
const f32 POINT_STEP = 2.2f, POINT_UP = 1.2f, POINT_RADIUS = 1.4f;
const f32 FLAME_SPEED = 0.3f;  // a count
const f32 SIZES[] = {1.0f, 1.2f, 1.5f};  // by the hammer's rank

struct Swing {
    bool isOn = false;
    bool isHeld = false;
    bool isLeft = false;
    f32 time = 0.0f;       // of the swing, which stands still while the breath is held
    f32 heldTime = 0.0f;
    eft::Handle flame;
    snd::VoiceHandle roar;
};
Swing s_Swing;

bool IsFire() {
    return pce::features::IsReady("play_as") && portPlayAs() == PORT_PLAY_AS_BOWSER && pouch::g_PouchData->side == pouch::SIDE_MARIO;
}

/** The way that the paper looks, across the screen. */
math::Vec3 GetWay(const Player& player) {
    const f32 angle = const_cast<Player&>(player).m_ModelLoads.m_Model->getCameraAngle() * 0.017453292f;
    const f32 side = s_Swing.isLeft ? -1.0f : 1.0f;
    return math::Vec3(side * cosf(angle), 0.0f, side * sinf(angle));
}

void EndFlame() {
    if (s_Swing.flame.isValid()) {
        eft::g_Manager->fadeEffect(s_Swing.flame.m_Effect);
    }
    s_Swing.flame = eft::Handle();
    if (s_Swing.roar.isValid()) {
        s_Swing.roar.Get<snd::Voice>()->Stop(snd::Fade(0.0f), false);
    }
    s_Swing.roar = snd::VoiceHandle();
}

void StartFlame(Player* player) {
    EndFlame();
    const math::Vec3 way = GetWay(*player);
    const math::Vec3 mouth = player->m_Position + way * MOUTH_AHEAD + math::Vec3(0.0f, MOUTH_UP, 0.0f);
    const s32 rank = std::min(std::max(static_cast<s32>(pouch::g_PouchData->getHammerLv()), 1), 3);
    // By itself it blows to the left of a camera that looks straight ahead.
    const f32 turn = -player->m_ModelLoads.m_Model->getCameraAngle() + (s_Swing.isLeft ? 0.0f : 180.0f);
    s_Swing.flame = eft::g_Manager->entry(pce::hero_moves::FLAME, mouth, math::Vec3(0.0f, turn, 0.0f), SIZES[rank - 1], false);
    pce::hero_moves::ColourFlame(s_Swing.flame.m_Effect, rank);
    if (eft::Effect* effect = s_Swing.flame.m_Effect) {
        effect->m_PauseFlags = 0;
        for (eft::Emitter* emitter : effect->m_Emitters) {
            if (emitter != nullptr) {
                emitter->m_PauseFlags = 0;
            }
        }
    }
    player->playSE("V_KPA_Fire", 1.0f, 0.0f);
    s_Swing.roar = player->playSE("SE_KPA_Fire_lp", 1.0f, 0.0f);
}

void PlacePoints(Player* player, f32 age) {
    const math::Vec3 way = GetWay(*player);
    for (s32 i = 0; i < POINTS; i++) {
        const f32 far = POINT_STEP * static_cast<f32>(i + 1);
        pce_PlaceFlame(player, i, way * (MOUTH_AHEAD + far) + math::Vec3(0.0f, POINT_UP, 0.0f), POINT_RADIUS,
                       age >= 0.0f && far <= FLAME_SPEED * age);
    }
}

bool IsHeld(Player* player) {
    const f32 x = player->m_Key.keys.stickX, y = player->m_Key.keys.stickY;
    return (hid::g_Manager->m_PadHold & hid::PAD_B) != 0 && x * x + y * y < 0.04f && player->isFree();
}

void Watch() {
    if (s_Swing.flame.isValid()) {
        pce::hero_moves::HoldFlameColour();
    }
    if (!s_Swing.isOn) {
        return;
    }
    Player* player = pce::features::GetPlayer();
    const PlayerState* state = player != nullptr ? static_cast<const PlayerState*>(player->m_StateManager->m_Current) : nullptr;
    if (state == nullptr || state->m_Id != STATE_HAMMER) {
        // Something cut it short.
        EndFlame();
        if (player != nullptr) {
            PlacePoints(player, -1.0f);
        }
        s_Swing = Swing();
    }
}
pce::features::EachFrame s_Watch(Watch);

}  // namespace

void pce_SwingBegins(Player* player) {
    EndFlame();
    s_Swing = Swing();
    s_Swing.isOn = IsFire() && player == pce::features::GetPlayer();
    s_Swing.isLeft = player->m_Direction.isLeft();
}

bool pce_SwingGoesOn(Player* player) {
    if (!s_Swing.isOn || player != pce::features::GetPlayer()) {
        return false;
    }
    const f32 counts = player->m_Owner->m_Clock->m_Frames;
    const f32 last = s_Swing.time;
    if (last < FLAME) {
        s_Swing.isLeft = player->m_Direction.isLeft();  // he may still turn
    }
    if (last >= HOLD && last < END && (s_Swing.isHeld || last < HOLD + counts) && IsHeld(player)) {
        s_Swing.isHeld = true;
        s_Swing.heldTime += counts;
        PlacePoints(player, s_Swing.time - FLAME + s_Swing.heldTime);
        return true;
    }
    if (s_Swing.isHeld) {
        s_Swing.isHeld = false;
        s_Swing.time = std::max(s_Swing.time, CLOSE);
        EndFlame();
    }
    s_Swing.time += counts;
    if (last < FLAME && s_Swing.time >= FLAME) {
        StartFlame(player);
    } else if (last < CLOSE && s_Swing.time >= CLOSE) {
        EndFlame();
    }
    PlacePoints(player, s_Swing.time < CLOSE ? s_Swing.time - FLAME : -1.0f);
    return s_Swing.time < END;
}

void pce_SwingEnds() {
    EndFlame();
    if (Player* player = pce::features::GetPlayer()) {
        if (s_Swing.isOn) {
            PlacePoints(player, -1.0f);
        }
    }
    s_Swing = Swing();
}

bool pce_IsSwingFire() { return s_Swing.isOn; }

bool pce_IsFlame(std::string_view name) { return name.substr(0, 10) == "pce_flame_"; }

bool pce_FlameHits(const wld::chr::Chr* chr) {
    const auto* npc = dynamic_cast<const wld::fld::npc::Npc*>(chr);
    return s_Swing.isOn && npc != nullptr && npc->m_IsEnemy;
}

namespace pce {
namespace hero_moves {

Pose GetFirePose(bool left) {
    Pose pose;
    if (!s_Swing.isOn) {
        return pose;
    }
    pose.file = "KPA";
    // Drawn as big as in his own chapters he would not fit under Mario's doors.
    pose.scale = 70;
    const f32 time = s_Swing.time;
    if (time < LUNGE) {
        pose.own = "N_AttackA1";
        pose.share = time / LUNGE;
    } else if (time < BREATH) {
        pose.own = "N_AttackA2";
        pose.share = (time - LUNGE) / (BREATH - LUNGE);
    } else if (time < CLOSE) {
        pose.own = "N_AttackA3";
        pose.share = fmodf(time - BREATH + s_Swing.heldTime, LOOP) / LOOP;
    } else {
        pose.own = "N_AttackA4";
        pose.share = std::min(1.0f, (time - CLOSE) / (END - CLOSE));
    }
    return pose;
}

}  // namespace hero_moves
}  // namespace pce
