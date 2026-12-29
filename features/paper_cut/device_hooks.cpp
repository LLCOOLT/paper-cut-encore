// Pointers that Paper Cut's pages fill in for the game to call, and the one of them that this game answers: running faster.
#include <algorithm>

#include "encore/hero_moves.h"
#include "framework/kit.h"
#include "port/ac_cue.h"
#include "port/captions.h"
#include "port/discover.h"
#include "port/gameplus.h"
#include "port/qol.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tlog_ledger.h"
#include "port/video_export.h"
#include "shared/shared.h"
#include "snd/manager.h"
#include "wld/chr/chr.h"
#include "wld/fld/player/player.h"

extern "C" {

int (*gPortWalkBoostHeld)(int port) = nullptr;

// Missing: the battle's timing told to the controller. This game's battle calls its own (features/haptics).
void (*gPortHapticsCue)(int port, int kind) = nullptr;
// The triggers that a running command wants pulled: features/battle_cues tells them.
int gPortHapticsTriggers[4] = {};
unsigned gPortHapticsTriggersAt = 0;

// Missing: the next partner called by one button on the field.
int (*gPortQuickSwapHeld)(void) = nullptr;

// Missing: each sound of the game told by its GameCube name, for a controller's speaker.
void (*gPortSfxHeard)(const char* name) = nullptr;

// Missing: what the GameCube disc's shops sell, for the log of tattles.
const void* (*gPortShopLedgerTable)(const char* name) = nullptr;
int (*gPortShopLedgerDiscStock)(void) = nullptr;

// Missing: Goombella's words about people of Paper Cut's own.
const char* (*gPortTattleTagHook)(const char* name) = nullptr;

// Missing: the mixed sound of a replay as it is made, for its video.
void (*portVideoAudioTap)(const short* stereo, unsigned frames) = nullptr;

}  // extern "C"

/** Two blue switches count down together (hei_00): the second is his partner's to hit, not a sprinting Mario's. */
int portPairTimerCounting(void) { return snd::g_Manager != nullptr && snd::g_Manager->CountVoice("SE_EVT_hei_Count_lp") > 0; }

/** How much faster the player at controller `port` goes, by his own button: features/coop asks for the others'. */
float portWalkBoostFor(int port) {
    if (portGameplus("walk_boost") == 0 || gPortWalkBoostHeld == nullptr || !gPortWalkBoostHeld(port) || portPairTimerCounting()) {
        return 1.0f;
    }
    static bool s_IsTold = false;
    if (!s_IsTold) {
        s_IsTold = true;
        portDiscoverUsed("sprint");
    }
    return std::max(static_cast<f32>(portGameplus("walk_boost_speed")) / 100.0f, 0.1f);
}

namespace {

using wld::fld::player::PlayerStyle;

/** A style's own speeds and those it was given. Another style, or one that was filled anew, has neither. */
struct Changed {
    PlayerStyle* style = nullptr;
    f32 ownRun = 0.0f, ownMax = 0.0f;
    f32 run = 0.0f, max = 0.0f;
} s_Changed;

/**
 * Only while he is free to walk: scenes move him at the game's own speed. And faster only on the ground, so that a jump goes
 * no farther than the game's own and clears no gap that the rooms keep for a partner.
 */
f32 GetScale(const wld::fld::player::Player& mario) {
    if (!pce::features::IsFieldFree() || portPairTimerCounting()) {
        return 1.0f;
    }
    // "Run speed", which players who share a world leave as it is, and on top of it the button that sprints.
    f32 scale = portStateSyncOn() == 0 ? static_cast<f32>(portSettings()->runSpeed) / 100.0f : 1.0f;
    scale *= portWalkBoostFor(0);
    const bool isInAir = (mario.m_StatusFlags & (wld::chr::STATUS_JUMP | wld::chr::STATUS_FALL)) != 0;
    return isInAir ? std::min(scale, 1.0f) : scale;
}

pce::shared::EachFrame s_Frame([] {
    wld::fld::player::Player* mario = pce::features::GetPlayer();
    PlayerStyle* style = mario != nullptr ? mario->m_Style.get() : nullptr;
    if (style == nullptr) {
        s_Changed = {};
        return;
    }
    const f32 scale = GetScale(*mario);
    if (scale == 1.0f && s_Changed.style == nullptr) {
        return;
    }
    if (style != s_Changed.style || style->m_RunSpeed != s_Changed.run || style->m_SpeedMax != s_Changed.max) {
        s_Changed = {style, style->m_RunSpeed, style->m_SpeedMax, style->m_RunSpeed, style->m_SpeedMax};
    }
    // Both from the style's own, so that nothing adds up. The most he may move in a frame grows with it.
    style->m_RunSpeed = s_Changed.run = s_Changed.ownRun * scale;
    style->m_SpeedMax = s_Changed.max = s_Changed.ownMax * scale;
    if (scale == 1.0f) {
        s_Changed = {};
    }
});

}  // namespace

void pce_KeepsJump(wld::fld::player::Player* mario) {
    PlayerStyle* style = mario->m_Style.get();
    if (style == nullptr || style != s_Changed.style || style->m_RunSpeed != s_Changed.run || s_Changed.run <= s_Changed.ownRun) {
        return;
    }
    style->m_RunSpeed = s_Changed.ownRun;
    style->m_SpeedMax = s_Changed.ownMax;
    mario->m_MoveSpeed = std::min(mario->m_MoveSpeed, mario->getRunSpeed());
    s_Changed = {};
}
