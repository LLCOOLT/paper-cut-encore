// Chaos mode: a clock that runs while Mario is on the field or in a battle, and one effect of the list below each time it
// has run down. The lasting ones are kept up frame by frame and put back at their end, when the switch goes off, and
// when no file is played any more; in scenes, menus and battles they rest, so a scene has its own sizes and its own camera.
// What needs the game's script functions is done by chaos_mode.as.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

#include <random>
#include <vector>

#include "encore/features.h"
#include "encore/steady.h"
#include "framework/kit.h"
#include "gfx/cam/viewproj.h"
#include "gfx/camera.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "paper_pose/paper_pose.h"
#include "pce/input.h"
#include "port/crowd.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/toggles.h"
#include "pouch/pouch.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/cam/manager.h"
#include "wld/fld/player/player.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace chaos_mode {
namespace {

using wld::fld::player::g_MoveWork;

const s32 SECOND = 30;  // the game's frames
const s32 EVERY = 30 * SECOND;
const s32 LASTS = 15 * SECOND;
const s32 NOTICE = 3 * SECOND;
const s32 COIN_EVERY = 6;

enum Where { FIELD, BATTLE, BOTH };

struct Effect {
    const char* label;
    const char* name;  // Paper Cut's, for its own code
    Where where;
    void (*start)();   // null: nothing at once
    void (*keep)();    // in every frame while it lasts; null: over at once
    void (*finish)();  // null: nothing to put back
};

/** A recorded run has to play the same again, and a session's games have to stay alike: neither has chance effects of its own. */
bool IsOn() { return pce_GetOption("chaos_mode.on") != 0 && portReplayActive() == 0 && portStateSyncOn() == 0; }

s32 Random(s32 count) {
    static std::mt19937 s_Engine{std::random_device{}()};
    return static_cast<s32>(pce_GetSeed(s_Engine()) % static_cast<u32>(count));
}

// --- on the field ------------------------------------------------------------------------------------------------------

/**
 * Mario's scale goes from `from` to `to`. Any other one is the game's (smaller in the background) and stays, and so does
 * the sign of z, by which the game turns the model round.
 */
void ChangeSize(f32 from, f32 to) {
    wld::fld::player::Player* mario = features::GetPlayer();
    if (mario != nullptr && mario->m_Scale.get_x() == from) {
        mario->m_Scale = math::Vec3(to, to, mario->m_Scale.get_z() < 0.0f ? -to : to);
    }
}

const f32 UPSIDE_DOWN = 180.0f;

/** The camera's turn around the line it looks along: upside down, or the room's own again. */
void TurnCamera(bool isTurned) {
    static f32 s_Own = 0.0f;
    ::gfx::Camera* camera = g_Wld != nullptr && g_Wld->m_GfxObj != nullptr ? g_Wld->m_GfxObj->getCamera3d() : nullptr;
    wld::cam::Manager* manager = camera != nullptr ? static_cast<wld::cam::Manager*>(camera->m_Controller->m_State) : nullptr;
    if (manager != nullptr) {
        ::gfx::cam::View* view = manager->current()->m_View;
        if (isTurned == (view->m_TwistDeg == UPSIDE_DOWN)) {
            return;
        }
        if (isTurned) {
            s_Own = view->m_TwistDeg;
        }
        const f32 degrees = isTurned ? UPSIDE_DOWN : s_Own;
        view->m_TwistDeg = degrees;
        view->m_TwistRad = degrees * static_cast<f32>(M_PI) / 180.0f;
    }
}

bool s_AreFlipped = false;
keys::Filter s_Filter([] { return s_AreFlipped; }, [](input::PlayerState& pad) {
    pad.leftX = -pad.leftX;
    pad.leftY = -pad.leftY;
});

/** How all characters look, until the next call. */
void Pose(bool heads, bool thin, bool spins) {
    pose::Request request;
    request.heads = heads;
    request.thin = thin;
    request.spins = spins;
    pose::SetRequest(request);
}
void EndPose() { Pose(false, false, false); }

s32 s_CoinFrame = 0;

// --- in a battle -------------------------------------------------------------------------------------------------------

bool IsAudienceReady() {
    using namespace wld::btl;
    return g_BattleWork != nullptr && g_BattleWork->m_Audience != nullptr && g_BattleWork->m_SeqStage >= BATTLE_STAGE_FIRST_ACT &&
           (g_BattleWork->m_BattleFlags & (BATTLEFLAG_END | BATTLEFLAG_BATTLE_ON_AUDIENCE_AREA)) == 0 &&
           (g_BattleWork->m_Audience->m_BaseFlags & audience::BATTLE_AUDIENCEBASE_FLAG_NO_DRAW) == 0;
}

// --- the list ----------------------------------------------------------------------------------------------------------

const Effect EFFECTS[] = {
    {"CHAOS_MODE_GIANT", "Giant Mario", FIELD, nullptr, [] { ChangeSize(1.0f, 2.0f); }, [] { ChangeSize(2.0f, 1.0f); }},
    {"CHAOS_MODE_TINY", "Tiny Mario", FIELD, nullptr, [] { ChangeSize(1.0f, 0.5f); }, [] { ChangeSize(0.5f, 1.0f); }},
    {"CHAOS_MODE_FLIPPED", "Flipped controls", FIELD, nullptr, [] { s_AreFlipped = true; }, [] { s_AreFlipped = false; }},
    {"CHAOS_MODE_UPSIDE_DOWN", "Upside down", FIELD, nullptr, [] { TurnCamera(true); }, [] { TurnCamera(false); }},
    {"CHAOS_MODE_COIN_RAIN", "Coin rain", FIELD, [] { s_CoinFrame = 0; },
     [] {
         if (features::IsFieldFree() && s_CoinFrame++ % COIN_EVERY == 0) {
             pce_RunEvent("chaos_coin", 1);
         }
     },
     nullptr},
    {"CHAOS_MODE_BLAST", "Bob-omb!", FIELD, [] { pce_RunEvent("chaos_blast", 1); }, nullptr, nullptr},
    {"CHAOS_MODE_MOON", "Moon gravity", FIELD, nullptr, [] { g_MoveWork.moonGravity = true; }, [] { g_MoveWork.moonGravity = false; }},
    {"CHAOS_MODE_BIG_HEADS", "Big heads", BOTH, nullptr, [] { Pose(true, false, false); }, EndPose},
    {"CHAOS_MODE_PAPER_THIN", "Paper-thin", BOTH, nullptr, [] { Pose(false, true, false); }, EndPose},
    {"CHAOS_MODE_SPIN", "Spinning paper", BOTH, nullptr, [] { Pose(false, false, true); }, EndPose},
    // The audience does these (features/paper_cut/online_crowd.cpp).
    {"CHAOS_MODE_GIFT", "A gift from the stands", BATTLE, [] { portCrowdPushGame(PORT_CROWD_GIFT); }, nullptr, nullptr},
    {"CHAOS_MODE_ROCK", "A rock from the stands", BATTLE, [] { portCrowdPushGame(PORT_CROWD_ROCK); }, nullptr, nullptr},
    {"CHAOS_MODE_STAR", "A little Star Power", BATTLE, [] { portCrowdPushGame(PORT_CROWD_STAR); }, nullptr, nullptr},
    {"CHAOS_MODE_DRAIN", "Star Power drained", BATTLE, [] { portCrowdPushGame(PORT_CROWD_DRAIN); }, nullptr, nullptr},
    {"CHAOS_MODE_BINGO", "Bingo!", BATTLE, [] { portCrowdPushGame(PORT_CROWD_BINGO); }, nullptr, nullptr},
    {"CHAOS_MODE_CHEER", "The crowd cheers", BATTLE, [] { portCrowdPushGame(PORT_CROWD_CHEER); }, nullptr, nullptr},
};

const Effect* s_Effect = nullptr;  // the one that lasts
bool s_IsKept = false;             // it is on, and not at rest
s32 s_Left = 0;
s32 s_UntilNext = EVERY;
const Effect* s_Shown = nullptr;
s32 s_ShownLeft = 0;

/** Puts back what the effect changed, until it is kept up again. */
void Rest() {
    if (s_IsKept && s_Effect->finish != nullptr) {
        s_Effect->finish();
    }
    s_IsKept = false;
}

void Finish() {
    Rest();
    s_Effect = nullptr;
}

void StartNext(bool isBattle) {
    std::vector<const Effect*> effects;
    for (const Effect& effect : EFFECTS) {
        // On the moon its gravity would be no change.
        const bool isMoon = strcmp(effect.label, "CHAOS_MODE_MOON") == 0;
        if (effect.where != (isBattle ? FIELD : BATTLE) && !(isMoon && features::GetPlayer()->isMoonGravity())) {
            effects.push_back(&effect);
        }
    }
    // A test sees them all: one after the other in the list's order.
    static const bool s_IsInOrder = getenv("PCE_CHAOS_ORDER") != nullptr;
    static size_t s_Next = 0;
    const size_t index = s_IsInOrder ? s_Next++ % effects.size() : static_cast<size_t>(Random(static_cast<s32>(effects.size())));
    const Effect* effect = effects[index];
    Finish();
    fprintf(stderr, "[chaos] %s begins\n", effect->label);
    if (effect->start != nullptr) {
        effect->start();
    }
    s_Shown = effect;
    s_ShownLeft = effect->keep != nullptr ? LASTS : NOTICE;
    if (effect->keep != nullptr) {
        s_Effect = effect;
        s_Left = LASTS;
    }
}

features::EachFrame s_Frame([] {
    if (!IsOn() || !features::IsInGame()) {
        Finish();
        s_UntilNext = EVERY;
        s_ShownLeft = 0;
        return;
    }
    const bool isBattle = hud::IsInBattle();
    // The clock rests in scenes, menus and on the way to another room.
    if (isBattle ? !IsAudienceReady() : !features::IsFieldFree()) {
        Rest();
        return;
    }
    if (s_ShownLeft > 0) {
        s_ShownLeft--;
    }
    if (s_Effect != nullptr) {
        // A battle has its own sizes and camera, but its characters can look like that too.
        if (isBattle && s_Effect->where == FIELD) {
            Rest();
        } else {
            s_IsKept = true;
            s_Effect->keep();
        }
        if (--s_Left <= 0) {
            fprintf(stderr, "[chaos] %s ends\n", s_Effect->label);
            Finish();
        }
    }
    if (--s_UntilNext <= 0) {
        s_UntilNext = EVERY;
        StartNext(isBattle);
    }
});

}  // namespace
}  // namespace chaos_mode
}  // namespace pce

/** What has just begun or lasts, for the notice of Paper Cut's own code (settings/features/toggles.cpp); null: nothing. */
extern "C" const char* portChaosEffect(int* msLeft) {
    using namespace pce::chaos_mode;
    if (s_Shown == nullptr || s_ShownLeft <= 0 || !IsOn()) {
        return nullptr;
    }
    if (msLeft != nullptr) {
        *msLeft = s_ShownLeft * 1000 / SECOND;
    }
    return s_Shown->name;
}
