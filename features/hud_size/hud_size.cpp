// Paper Cut's HUD size and "Widescreen HUD at the edges": the status bar and the battle's gauges larger or smaller, and the two
// halves of the bar at the edges of a wider picture.
//
// The bar is one model as wide as a 16:9 picture. So a larger one takes two rows where the picture isn't wide enough for it:
// HP and FP at the upper left, the star power and the coins below them at the upper right.
#include <string.h>

#include <algorithm>

#include "framework/kit.h"
#include "gfx/lct/locator.h"
#include "nn/g3d/g3d_SkeletonObj.h"
#include "paper_cut/comfort_setting.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "wide_picture/wide_picture.h"
#include "wld/btl/battle.h"
#include "wld/btl/ui/ui.h"

namespace {

// Half the picture, in the units of the HUD's models; the bar's middle, its height with the gap over it, and the way it goes up
// to leave the picture.
const f32 HALF_WIDTH = 960.0f, HALF_HEIGHT = 540.0f;
const f32 BAR_Y = 484.0f, BAR_HEIGHT = 92.0f, BAR_WAY = 110.0f;

const pce::paper_cut::Setting s_Percent("hud_scale");
const pce::paper_cut::Setting s_AtEdges("wide_hud");

/** The parts of the bar: each one's bone, and which upper corner it keeps to (0: the middle, for the shadow behind them all). */
const struct {
    const char* bone;
    int side;
} BAR_PARTS[] = {
    {"Lct_Hp_MAR", -1}, {"Lct_Hp_Party", -1}, {"Lct_Fp", -1}, {"Sp", 1}, {"SpSkill", 1}, {"IO_Coin", 1}, {"Sdw", 0},
};
// What stands at the lower left: which buttons open which pages.
const char* const KEY_PARTS[] = {"Lct_Key", "Lct_KeyAssign_1", "Lct_KeyAssign_2"};

/** Where the bone's own movement has it, beside its parent. */
float32x4_t GetOwnPlace(const gfx::lct::Manager* locators, s32 bone) { return locators->m_Skeleton->GetLocalMtxArray()[bone].mtx._m.val[3]; }
f32 GetOwnY(const gfx::lct::Manager* locators, const char* name) {
    const s32 bone = locators->findBoneIndex(name);
    return bone >= 0 ? vgetq_lane_f32(GetOwnPlace(locators, bone), 1) : 0.0f;
}

/** Makes a bone and all on it larger, and moves it. */
void Change(gfx::lct::Manager* locators, const char* name, f32 scaleX, f32 scaleY, f32 x, f32 y) {
    const s32 bone = locators->findBoneIndex(name);
    if (bone < 0) {
        return;
    }
    gfx::lct::Locator* locator = locators->findLocator(bone);
    if (locator == nullptr) {
        locator = locators->add(bone);
    }
    locator->m_Scale->setX(scaleX);
    locator->m_Scale->setY(scaleY);
    locator->m_Translate->setX(x);
    locator->m_Translate->setY(y);
    locator->m_IsEnabled = true;
}

void ChangeBar(gfx::lct::Manager* locators, f32 scale, f32 width) {
    const bool isAtEdges = s_AtEdges.IsOn() && width > 1.0f;
    const bool hasTwoRows = scale > width + 0.001f;
    // 1 with the bar in its place, 0 once it is gone. The coins come and go on their own as well; without the rest they are on top.
    const f32 way = GetOwnY(locators, "IO"), shown = std::clamp(1.0f - way / BAR_WAY, 0.0f, 1.0f);
    const f32 top = HALF_HEIGHT - BAR_Y;  // the picture's edge, from the bar's middle
    for (const auto& part : BAR_PARTS) {
        const bool isCoin = strcmp(part.bone, "IO_Coin") == 0;
        // The corner that stays where it is while the part grows; then the corner itself goes to the picture's edge.
        // (A part grows around its own bone.)
        const s32 bone = locators->findBoneIndex(part.bone);
        const f32 ownX = bone >= 0 ? vgetq_lane_f32(GetOwnPlace(locators, bone), 0) : 0.0f;
        const f32 kept = hasTwoRows || isAtEdges ? HALF_WIDTH * static_cast<f32>(part.side) : 0.0f;
        const f32 corner = kept - ownX, edge = (isAtEdges ? kept * width : kept) - ownX;
        const f32 row = hasTwoRows && part.side > 0 ? -BAR_HEIGHT * scale * shown : 0.0f;
        const f32 ownWay = isCoin ? GetOwnY(locators, part.bone) : way;
        const f32 scaleX = part.side != 0 ? scale : isAtEdges ? width : hasTwoRows ? 1.0f : scale;
        const f32 scaleY = part.side == 0 && hasTwoRows ? scale * 2.0f : scale;
        Change(locators, part.bone, scaleX, scaleY, edge - corner * scaleX, top * (1.0f - scaleY) + row + std::max(scale - 1.0f, 0.0f) * ownWay);
    }
    // These always go to the edge: they wait beside a 16:9 picture until they are shown, and a wider one would show them there.
    const f32 left = HALF_WIDTH * width;
    for (const char* part : KEY_PARTS) {
        const s32 bone = locators->findBoneIndex(part);
        if (bone >= 0) {
            const float32x4_t at = GetOwnPlace(locators, bone);
            Change(locators, part, scale, scale, -left + scale * (vgetq_lane_f32(at, 0) + HALF_WIDTH) - vgetq_lane_f32(at, 0),
                   (-HALF_HEIGHT - vgetq_lane_f32(at, 1)) * (1.0f - scale));
        }
    }
}

/** Sizes one of the battle's layouts, which are as large as the picture, so that its point at the bottom edge stays in place. */
void KeepAtBottom(wld::btl::ui::UIBase* ui, f32 x, f32 scale) {
    ui->m_Scale = math::Vec3(scale, scale, 1.0f);
    if (ui->m_Position.get_y() > -900.0f) {  // (it waits below the picture)
        ui->m_Position = math::Vec3(x * (1.0f - scale), -HALF_HEIGHT * (1.0f - scale), 0.0f);
    }
}

pce::features::EachFrame s_Frame([] {
    static bool s_IsChanged = false;
    const f32 scale = static_cast<f32>(std::clamp<s32>(s_Percent.Get(), 50, 150)) / 100.0f;
    const f32 width = std::max(wide_picture::GetWidth(), 1.0f);
    const bool isChanged = scale != 1.0f || width > 1.0f;
    if (!isChanged && !s_IsChanged) {
        return;
    }
    s_IsChanged = isChanged;

    // The model is made anew with each scene, so this is done in every frame.
    ui::Layer* status = ui::g_Manager != nullptr ? ui::g_Manager->findBind("Info_Status") : nullptr;
    if (status != nullptr && !status->m_Parts.empty() && status->m_Model != nullptr && status->m_Model->m_Obj != nullptr &&
        status->m_Model->m_Obj->m_Locators != nullptr) {
        ChangeBar(status->m_Model->m_Obj->m_Locators, scale, width);
    }

    wld::btl::BattleWork* btl = wld::btl::g_BattleWork;
    if (btl != nullptr && btl->m_Active && btl->m_UIManager != nullptr && btl->m_UIManager->m_Created) {
        wld::btl::ui::Manager* uiMgr = btl->m_UIManager;
        if (auto* ap = uiMgr->getUI<wld::btl::ui::UIElementAP>()) {
            ap->m_Scale = math::Vec3(scale, scale, 1.0f);
        }
        if (auto* help = uiMgr->getUI<wld::btl::ui::UIHelpAC>()) {
            KeepAtBottom(help, 0.0f, scale);
        }
        if (auto* aud = uiMgr->getUI<wld::btl::ui::UIAudience>()) {
            KeepAtBottom(aud, -HALF_WIDTH, scale);
        }
    }
});

}  // namespace
