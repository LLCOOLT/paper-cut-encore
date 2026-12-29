#include "pixls.h"

#include <math.h>
#include <string.h>

#include "encore/features.h"
#include "hud/hud.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "spm_roster.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace spm_guests {
namespace {

const PixlInfo kPixls[PIXL_COUNT] = {
    {PIXL_NONE, "none", "None", "", 0x00000000, 0x00000000, -1, 0},
    {PIXL_TIPPI, "tippi", "Tippi", "SPM_GUESTS_PIXL_EFFECT_TIPPI", 0x62e8ffff, 0xfff08aff, -1, 0},
    {PIXL_THOREAU, "thoreau", "Thoreau", "SPM_GUESTS_PIXL_EFFECT_THOREAU", 0x6aa0ffff, 0xe8f4ffff, 0, 1},
    {PIXL_BOOMER, "boomer", "Boomer", "SPM_GUESTS_PIXL_EFFECT_BOOMER", 0xff6240ff, 0xffe870ff, 1, 3},
    {PIXL_SLIM, "slim", "Slim", "SPM_GUESTS_PIXL_EFFECT_SLIM", 0xf2f0dcff, 0x90a8c8ff, 2, 6},
    {PIXL_THUDLEY, "thudley", "Thudley", "SPM_GUESTS_PIXL_EFFECT_THUDLEY", 0x80d878ff, 0xfff4c0ff, 3, 2},
    {PIXL_CARRIE, "carrie", "Carrie", "SPM_GUESTS_PIXL_EFFECT_CARRIE", 0x70f0c8ff, 0xff9cd8ff, 4, 4},
    {PIXL_FLEEP, "fleep", "Fleep", "SPM_GUESTS_PIXL_EFFECT_FLEEP", 0xffb8e0ff, 0x80f0ffff, 5, 5},
    {PIXL_CUDGE, "cudge", "Cudge", "SPM_GUESTS_PIXL_EFFECT_CUDGE", 0xe8c040ff, 0x583820ff, 6, 3},
    {PIXL_DOTTIE, "dottie", "Dottie", "SPM_GUESTS_PIXL_EFFECT_DOTTIE", 0xffd060ff, 0xff6080ff, 2, 7},
    {PIXL_BARRY, "barry", "Barry", "SPM_GUESTS_PIXL_EFFECT_BARRY", 0x88f8a0ff, 0x3868c8ff, 1, 2},
    {PIXL_DASHELL, "dashell", "Dashell", "SPM_GUESTS_PIXL_EFFECT_DASHELL", 0xff8048ff, 0xfff490ff, 7, 4},
    {PIXL_PICCOLO, "piccolo", "Piccolo", "SPM_GUESTS_PIXL_EFFECT_PICCOLO", 0xd8a0ffff, 0xff70c8ff, 4, 7},
};

float s_Phase = 0.0f;
float s_SavedGroundSpeed = 1.0f;
float s_SavedHipMax = 0.6f;
float s_SavedHeightDamping = 0.0f;
bool s_HasSavedMove = false;
int s_AppliedPixl = PIXL_NONE;

void RestoreMoveWork() {
    if (!s_HasSavedMove) return;
    wld::fld::player::g_MoveWork.groundSpeedScale = s_SavedGroundSpeed;
    wld::fld::player::g_MoveWork.hipAttackSpeedMax = s_SavedHipMax;
    wld::fld::player::g_MoveWork.heightDamping = s_SavedHeightDamping;
    s_HasSavedMove = false;
    s_AppliedPixl = PIXL_NONE;
}

void UpdatePixlEffects() {
    s_Phase += 0.08f;
    if (s_Phase > 6283.185f) {
        s_Phase = 0.0f;
    }

    if (!hud::IsFieldFree() || !ArePixlsEnabled()) {
        RestoreMoveWork();
        return;
    }

    const PixlId active = GetActivePixl();
    const bool unlocked = active != PIXL_NONE && IsPixlUnlocked(active);
    const PixlId effective = unlocked ? active : PIXL_NONE;

    if (effective != s_AppliedPixl) {
        RestoreMoveWork();
        if (effective != PIXL_NONE) {
            s_SavedGroundSpeed = wld::fld::player::g_MoveWork.groundSpeedScale;
            s_SavedHipMax = wld::fld::player::g_MoveWork.hipAttackSpeedMax;
            s_SavedHeightDamping = wld::fld::player::g_MoveWork.heightDamping;
            s_HasSavedMove = true;
            s_AppliedPixl = effective;
        }
    }

    if (effective == PIXL_DASHELL) {
        wld::fld::player::g_MoveWork.groundSpeedScale = s_SavedGroundSpeed * 1.28f;
    } else if (effective == PIXL_THUDLEY) {
        wld::fld::player::g_MoveWork.hipAttackSpeedMax = s_SavedHipMax * 1.30f;
    } else if (effective == PIXL_CARRIE) {
        wld::fld::player::g_MoveWork.heightDamping = 0.22f;
    }
}

void DrawPixlEmblem(hud::Canvas& canvas, float x, float y, const PixlInfo& info, float bob) {
    const float cy = y + bob;
    const float r = 18.0f;
    switch (info.id) {
    case PIXL_TIPPI: {
        canvas.polygon({{x, cy}, {x - 22.0f, cy - 13.0f}, {x - 16.0f, cy + 8.0f}}, info.primary, hud::INK, 2.0f);
        canvas.polygon({{x, cy}, {x + 22.0f, cy - 13.0f}, {x + 16.0f, cy + 8.0f}}, info.accent, hud::INK, 2.0f);
        canvas.box(x - 4.0f, cy - 10.0f, 8.0f, 20.0f, 4.0f, hud::INK);
        break;
    }
    case PIXL_BOOMER:
        canvas.box(x - 14.0f, cy - 14.0f, 28.0f, 28.0f, 14.0f, info.primary, hud::INK, 2.5f);
        canvas.line({x + 6.0f, cy - 12.0f}, {x + 15.0f, cy - 22.0f}, 3.5f, info.accent);
        break;
    case PIXL_SLIM:
        canvas.line({x, cy - 20.0f}, {x, cy + 20.0f}, 5.0f, info.primary);
        canvas.line({x, cy - 20.0f}, {x, cy + 20.0f}, 2.0f, info.accent);
        break;
    case PIXL_BARRY:
        canvas.shield(x, cy, r + 2.0f, info.primary, info.accent);
        break;
    case PIXL_PICCOLO:
    case PIXL_FLEEP:
        canvas.star(x, cy, r, info.primary, hud::INK);
        canvas.star(x, cy, r * 0.45f, info.accent, hud::INK);
        break;
    case PIXL_DASHELL:
        canvas.polygon({{x - 18.0f, cy - 8.0f}, {x + 20.0f, cy}, {x - 18.0f, cy + 8.0f}}, info.primary, info.accent, 2.5f);
        break;
    case PIXL_THOREAU:
    case PIXL_CUDGE:
    case PIXL_THUDLEY:
    case PIXL_CARRIE:
    case PIXL_DOTTIE:
    default:
        canvas.polygon({{x, cy - r}, {x + r, cy}, {x, cy + r}, {x - r, cy}}, info.primary, hud::INK, 2.5f);
        canvas.box(x - 6.0f, cy - 6.0f, 12.0f, 12.0f, 6.0f, info.accent);
        break;
    }
}

void PaintPixlsHud(hud::Canvas& canvas) {
    if (!hud::IsInGame()) return;

    if (IsSpmSpritesActive()) {
        const std::u16string hero = u"Luigi / Peach / Bowser";
        canvas.plate(1760.0f, 36.0f, shared::GetText("SPM_GUESTS_SPRITES_BADGE", {hero}),
                     {.size = 22.0f, .color = hud::YELLOW, .align = hud::ALIGN_RIGHT}, hud::DARK);
    }

    if (!ArePixlsEnabled()) return;
    const PixlId active = GetActivePixl();
    if (active == PIXL_NONE) return;
    const PixlInfo* info = GetPixlInfo(active);
    if (info == nullptr) return;
    const bool unlocked = IsPixlUnlocked(active);
    const float bob = sinf(s_Phase) * 6.0f;

    // Companion emblem near Mario on the field.
    if (hud::IsFieldFree() && wld::fld::player::g_Manager != nullptr) {
        wld::fld::player::Player* mario = wld::fld::player::GetMario();
        if (mario != nullptr && mario->m_SystemCtrl != nullptr) {
            const math::Vec3 anchor = math::Vec3(mario->m_SystemCtrl->pos) + math::Vec3(-26.0f, 52.0f, 0.0f);
            hud::Point screen;
            if (hud::Project(anchor, &screen)) {
                DrawPixlEmblem(canvas, screen.x, screen.y, *info, bob);
                if (unlocked && active == PIXL_BARRY) {
                    hud::Point body;
                    if (hud::Project(math::Vec3(mario->m_SystemCtrl->pos) + math::Vec3(0.0f, 22.0f, 0.0f), &body)) {
                        canvas.shield(body.x, body.y, 44.0f + sinf(s_Phase * 2.0f) * 3.0f, 0x88f8a030, 0x88f8a0c0);
                    }
                }
            }
        }
    }

    // Compact status chip in the upper-left corner.
    const std::u16string displayName(info->name, info->name + strlen(info->name));
    const std::u16string role = unlocked ? shared::GetText(info->effectLabel)
                                         : shared::GetText("SPM_GUESTS_PIXL_LOCKED", {u"SPM"});
    const std::u16string chip = shared::GetText("SPM_GUESTS_PIXL_HUD", {displayName, role});
    DrawPixlEmblem(canvas, 60.0f, 118.0f, *info, bob * 0.35f);
    canvas.plate(90.0f, 96.0f, chip, {.size = 24.0f, .color = unlocked ? hud::WHITE : hud::BLUE, .align = hud::ALIGN_LEFT},
                 hud::DARK);
}

hud::Updater s_PixlUpdater(UpdatePixlEffects);
hud::Painter s_PixlPainter(PaintPixlsHud);

}  // namespace

const PixlInfo* GetPixlInfo(PixlId id) {
    if (id < PIXL_NONE || id >= PIXL_COUNT) return nullptr;
    return &kPixls[id];
}

PixlId GetActivePixl() {
    const int value = pce_GetOption("spm_guests.active_pixl");
    if (value < PIXL_NONE || value >= PIXL_COUNT) return PIXL_NONE;
    return static_cast<PixlId>(value);
}

bool ArePixlsEnabled() { return pce_GetOption("spm_guests.pixls") != 0; }

bool IsOwnPixlMoves() { return pce_GetOption("spm_guests.pixl_moves") != 0; }

bool IsTippiActive() { return ArePixlsEnabled() && GetActivePixl() == PIXL_TIPPI && IsPixlUnlocked(PIXL_TIPPI); }

bool IsFleepActive() { return ArePixlsEnabled() && GetActivePixl() == PIXL_FLEEP && IsPixlUnlocked(PIXL_FLEEP); }

bool IsSpmSpritesActive() { return pce_GetOption("spm_guests.spm_sprites") != 0; }

bool IsPixlUnlocked(PixlId id) {
    if (id == PIXL_NONE) return false;
    if (id == PIXL_TIPPI) return true;
    const int joinMode = pce_GetOption("spm_guests.pixl_join");
    if (joinMode == 2) return true;  // All from start
    const PixlInfo* info = GetPixlInfo(id);
    if (info == nullptr) return false;
    if (joinMode == 1) {
        if (pouch::g_PouchData == nullptr || info->unlockPartnerSlot <= 0 || info->unlockPartnerSlot >= pouch::PARTY_COUNT) {
            return true;
        }
        return pouch::g_PouchData->party[info->unlockPartnerSlot].joined;
    }
    // Mode 0: won from SPM bosses (boss index 0..7).
    return info->unlockBossIndex < 0 || IsSpmBossBeaten(info->unlockBossIndex);
}

}  // namespace spm_guests
}  // namespace pce
