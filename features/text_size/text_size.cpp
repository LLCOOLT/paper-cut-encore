// Paper Cut's "Large text" (settings/features/large_text.cpp) on the message windows, the menus, the shops and lists, the
// texts of a battle and the plates of the hud.
#include "text_size.h"

#include <string.h>

#include <algorithm>
#include <map>
#include <string>

#include "encore/feature_events.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "math/vector.h"
#include "msg/message.h"
#include "paper_cut/comfort_setting.h"
#include "port/large_text.h"
#include "ui/layer.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/ui/ui.h"

namespace {

const f32 HALF_WIDTH = 626.0f;
const f32 HALF_HEIGHT = 185.0f;
const f32 SCREEN_HALF_WIDTH = 960.0f, SCREEN_HALF_HEIGHT = 540.0f;
const f32 MARGIN = 20.0f;

f32 KeepOnScreen(f32 at, f32 half, f32 screenHalf) {
    const f32 room = std::max(screenHalf - half - MARGIN, 0.0f);
    return std::clamp(at, -room, room);
}

bool IsMenuBind(const std::string& name) {
    // hud_size owns Info_Status and Info_* status overlays.
    return name.compare(0, 5, "Info_") != 0;
}

f32 s_LastMenuScale = 1.0f;
f32 s_LastBattleScale = 1.0f;

void ApplyScaleToLayer(ui::Layer* layer, f32 scale) {
    if (layer == nullptr || layer->m_Parts.empty() || layer->m_Model == nullptr) {
        return;
    }
    layer->m_Model->m_Scale = float32x4_t{scale, scale, 1.0f, 0.0f};
}

void ApplyScaleToBtlLayer(wld::btl::ui::UILayer* layer, f32 scale) {
    if (layer == nullptr) {
        return;
    }
    layer->m_Scale = math::Vec3(scale, scale, 1.0f);
}

pce::features::EachFrame s_ScaleUi([] {
    const f32 menuScale = pce::text_scale::GetMenuScale();
    if (ui::g_Manager != nullptr && (menuScale > 1.001f || s_LastMenuScale > 1.001f)) {
        for (const auto& entry : ui::g_Manager->m_Binds) {
            if (IsMenuBind(entry.first)) {
                ApplyScaleToLayer(entry.second, menuScale);
            }
        }
        s_LastMenuScale = menuScale;
    }

    const f32 battleScale = pce::text_scale::GetBattleScale();
    wld::btl::BattleWork* btl = wld::btl::g_BattleWork;
    if (btl != nullptr && btl->m_Active && btl->m_UIManager != nullptr && btl->m_UIManager->m_Created &&
        (battleScale > 1.001f || s_LastBattleScale > 1.001f)) {
        wld::btl::ui::Manager* uiMgr = btl->m_UIManager;
        // (the ring and the list of moves: features/hud_size/battle_menus.cpp)
        if (auto* names = uiMgr->getUI<wld::btl::ui::UIEnemyName>()) {
            for (s32 i = 0; i < wld::btl::ui::ENEMY_NAME_MAX; i++) {
                ApplyScaleToBtlLayer(names->m_Names[i].m_Layer, battleScale);
            }
        }
        if (auto* msgs = uiMgr->getUI<wld::btl::ui::UIMessage>()) {
            for (s32 i = 0; i < wld::btl::ui::MESSAGE_EXPLAIN_MAX; i++) {
                ApplyScaleToBtlLayer(msgs->m_Explains[i].m_Layer, battleScale);
            }
        }
        s_LastBattleScale = battleScale;
    } else if (!btl || !btl->m_Active) {
        s_LastBattleScale = 1.0f;
    }
});

}  // namespace

namespace pce {
namespace text_scale {

// The windows of the game are pictures of one size: past these they would not fit in the screen.
f32 GetMessageScale() {
    static const pce::paper_cut::Setting s_HudSize("hud_scale");
    return std::clamp(portLargeTextMessages() * static_cast<f32>(s_HudSize.Get()) / 100.0f, 0.5f, 1.45f);
}
// Of the window's own size, which the letters have by themselves: what the window can't grow for a large text.
f32 GetLetterScale() { return std::clamp(portLargeTextMessages(), 1.0f, 2.0f) / std::clamp(portLargeTextMessages(), 1.0f, 1.45f); }
f32 GetNoteScale() { return std::clamp(portLargeTextScale(), 1.0f, 2.0f); }
f32 GetMenuScale() { return std::clamp(portLargeTextScale(), 1.0f, 1.45f); }
f32 GetBattleScale() { return GetMenuScale(); }

}  // namespace text_scale
}  // namespace pce

void pce_EnlargeWindow(const msg::Message& message, f32* scale, math::Vec3* place) {
    const f32 wanted = pce::text_scale::GetMessageScale();
    const bool isOnScreen = std::abs(place->get_x()) < SCREEN_HALF_WIDTH && std::abs(place->get_y()) < SCREEN_HALF_HEIGHT;
    if (wanted == 1.0f || message.isSmallTalk() || !isOnScreen) {
        return;
    }
    *scale = wanted;
    const f32 growth = HALF_HEIGHT * (*scale - 1.0f);
    const s32 side = message.m_Toge.m_Dir;
    const f32 up = side == msg::Toge::DIR_DOWN ? growth : side == msg::Toge::DIR_UP ? -growth : 0.0f;
    place->set_x(KeepOnScreen(place->get_x(), HALF_WIDTH * *scale, SCREEN_HALF_WIDTH));
    place->set_y(KeepOnScreen(place->get_y() + up, HALF_HEIGHT * *scale, SCREEN_HALF_HEIGHT));
}
