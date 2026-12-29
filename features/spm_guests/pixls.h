#pragma once
// All 12 Super Paper Mario Pixls and SPM Sprites look toggle.
// Companion visuals use original geometric paper-craft emblems on hud::Canvas (no copyrighted sprites bundled).

#include "hud/hud.h"
#include "types.h"

namespace pce {
namespace spm_guests {

enum PixlId {
    PIXL_NONE = 0,
    PIXL_TIPPI,
    PIXL_THOREAU,
    PIXL_BOOMER,
    PIXL_SLIM,
    PIXL_THUDLEY,
    PIXL_CARRIE,
    PIXL_FLEEP,
    PIXL_CUDGE,
    PIXL_DOTTIE,
    PIXL_BARRY,
    PIXL_DASHELL,
    PIXL_PICCOLO,
    PIXL_COUNT
};

struct PixlInfo {
    PixlId id;
    const char* key;
    const char* name;
    const char* effectLabel;
    hud::Color primary;
    hud::Color accent;
    s32 unlockBossIndex;   // -1 if starter/Tippi; else SPM boss index (0..7)
    s32 unlockPartnerSlot; // 0 starter, 1..7 party partner slot
};

const PixlInfo* GetPixlInfo(PixlId id);
PixlId GetActivePixl();
bool ArePixlsEnabled();
bool IsPixlUnlocked(PixlId id);
bool IsOwnPixlMoves();
bool IsTippiActive();
bool IsFleepActive();
bool IsSpmSpritesActive();

}  // namespace spm_guests
}  // namespace pce
