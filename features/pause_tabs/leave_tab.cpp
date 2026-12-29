// The Start menu's tab with an X (leave_tab.h): the game's own layout of a tab once more, in the look of the Settings one.
#include "leave_tab.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "game_ui/sheets.h"
#include "gfx/lct/locator.h"
#include "gfx/models/default_obj.h"
#include "leave_list.h"
#include "mods/loaded_textures.h"
#include "mods/pictures.h"
#include "nn/g3d/g3d_SkeletonObj.h"
#include "paper_cut/linked_paper.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/text_tags.h"
#include "port/launcher_back.h"
#include "port/tr.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "ui/hud/hud.h"
#include "ui/hud/items.h"
#include "ui/hud/win_model.h"
#include "ui/hud/win_root.h"

namespace pce {
namespace leave_tab {
namespace {

using namespace ui::hud;

// The game's tabs have room between them, which this one takes: each moves to the left by its share.
const char* const TABS[] = {"Lct_Tab_MAR", "Lct_Tab_Party", "Lct_Tab_Item", "Lct_Tab_Badge", "Lct_Tab_Log", "Lct_Tab_Setting"};
const f32 SHIFTS[] = {0.0f, -17.0f, -33.0f, -52.0f, -70.0f, -87.0f};
const f32 STEP = 114.0f;  // from the Settings tab to this one
const f32 REACH = 57.0f, LOWEST = 430.0f;  // for the mouse and a finger

struct Tab {
    game_ui::Layouts layouts;
    ui::Layer layer;
    std::shared_ptr<const linked::Picture> picture;
    bool isShown = false;
    int look = -1;  // 1: chosen
};

/** Never destroyed: at the end of the game its layout would ask for managers that are gone. */
Tab& GetTab() {
    static Tab* const s_Tab = new Tab();
    return *s_Tab;
}

bool s_IsOn = false;
enum { WISH_NONE, WISH_GO, WISH_OPEN } s_Wish = WISH_NONE;  // for when the Settings page is there

bool IsSettingsOpen(const WinWork* wp) { return wp->state == WIN_STATE_MENU + WIN_MENU_SETTING; }

const gfx::lct::Locator* GetSettingsTab() {
    ui::Layer& common = g_WinModel.m_Common;
    return common.m_Parts.empty() ? nullptr : common.findLocator(TABS[WIN_MENU_SETTING]);
}

void PlayTurn() { snd::se::Play("", "SE_SYS_Menu_Tab_Option", snd::Fade(0.0f), 0.0f, 1.0f); }

void Light(bool isOn) {
    s_IsOn = isOn;
    g_WinModel.m_Common.playPartAnim(TABS[WIN_MENU_SETTING], isOn ? "Tab_Stt_Default" : "Tab_Stt_ToSelect", 3, false, false, false);
}

void MoveTabs(bool hasRoom) {
    for (s32 menu = 0; menu < WIN_MENU_COUNT; menu++) {
        if (ui::BindModel* const part = g_WinModel.m_Common.findPartModel(TABS[menu])) {
            part->m_Translate[0] = hasRoom ? SHIFTS[menu] : 0.0f;
        }
    }
}

const char PICTURE[] = "Tab.6";  // the Settings tab with its gear, 130 x 170
const int WIDTH = 130, HEIGHT = 170, MIDDLE_X = 65, MIDDLE_Y = 100;

/** The game's picture of the Settings tab with an X where the gear was: the cloth from above it goes over the gear. */
void DrawX(std::vector<u8>* rgba) {
    const f32 GEAR = 27.0f, EDGE = 5.0f;           // how far the gear reaches, and what is blended around it
    const int ABOVE = 58;                          // from where the cloth is taken
    const f32 ARM = 13.5f, HALF = 5.0f;            // the X
    const std::vector<u8> from = *rgba;
    const u8* const paint = &from[(static_cast<size_t>(MIDDLE_Y) * WIDTH + MIDDLE_X - 14) * 4];  // the gear's own colour
    for (int y = MIDDLE_Y - 34; y <= MIDDLE_Y + 34; y++) {
        for (int x = MIDDLE_X - 34; x <= MIDDLE_X + 34; x++) {
            const f32 dx = fabsf(static_cast<f32>(x - MIDDLE_X)), dy = fabsf(static_cast<f32>(y - MIDDLE_Y));
            const f32 cloth = std::clamp((GEAR + EDGE - sqrtf(dx * dx + dy * dy)) / EDGE, 0.0f, 1.0f);
            const f32 along = std::clamp((dx + dy) * 0.5f, 0.0f, ARM);  // the nearest point of an arm, whose ends are round
            const f32 away = sqrtf((dx - along) * (dx - along) + (dy - along) * (dy - along));
            const f32 cross = std::clamp(HALF + 0.5f - away, 0.0f, 1.0f);
            for (int c = 0; c < 3; c++) {
                const size_t at = (static_cast<size_t>(y) * WIDTH + x) * 4 + c;
                f32 color = from[at] + (from[at - static_cast<size_t>(ABOVE) * WIDTH * 4] - from[at]) * cloth;
                color += (paint[c] - color) * cross;
                (*rgba)[at] = static_cast<u8>(color + 0.5f);
            }
        }
    }
    // (the game shows its own as it is, the one made here is taken for a photograph's colours and would come out darker)
    for (size_t at = 0; at < rgba->size(); at++) {
        if (at % 4 != 3) {
            const f32 color = static_cast<f32>((*rgba)[at]) / 255.0f;
            (*rgba)[at] = static_cast<u8>(std::clamp(color <= 0.0031308f ? color * 12.92f : 1.055f * powf(color, 1.0f / 2.4f) - 0.055f, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    }
}

void PutPicture(Tab& tab) {
    if (tab.picture == nullptr) {
        const nn::gfx::ResTexture* const texture = pce_FindLoadedTexture(PICTURE);
        std::vector<u8> rgba;
        int width = 0, height = 0;
        // (a texture pack may bring another size: then the gear stays, and the tab still works)
        if (texture == nullptr || !mods::ReadTexture(*texture, &rgba, &width, &height) || width != WIDTH || height != HEIGHT) {
            return;
        }
        DrawX(&rgba);
        tab.picture = linked::MakeWholePicture(rgba.data(), width, height);
    }
    if (tab.picture != nullptr) {
        linked::SetTexture(tab.layer.m_Model->m_Obj, PICTURE, *tab.picture);
    }
}

features::EachFrame s_Frame([] {
    Tab& tab = GetTab();
    if (!game_ui::IsStartMenuUp() || game_ui::GetScene() == nullptr) {
        s_IsOn = false;
        s_Wish = WISH_NONE;
        tab.layouts.release();
        tab.picture.reset();
        tab.isShown = false;
        tab.look = -1;
        return;
    }
    if (tab.layouts.isEmpty()) {
        const char* const name = g_WinModel.m_Common.m_Name != nullptr ? game_ui::GetPartLayout(g_WinModel.m_Common.m_Name, TABS[WIN_MENU_SETTING]) : nullptr;
        if (name == nullptr || !tab.layouts.add(&tab.layer, name)) {
            return;
        }
    }
    const gfx::lct::Locator* const beside = GetSettingsTab();
    if (beside == nullptr || beside->m_Skeleton->GetWorldMtxArray() == nullptr || !game_ui::IsBuilt(tab.layer)) {
        return;
    }
    const bool isShown = IsThere() && g_WinModel.m_Common.isShown();
    MoveTabs(IsThere());
    if (isShown != tab.isShown) {
        tab.isShown = isShown;
        if (isShown) {
            tab.layer.show();
            tab.layer.playAnim("Tab_In", 0, false, false, false);
            tab.layer.playAnim("Tab_View_Setting", 1, false, false, false);
            tab.layer.playAnim("Tab_Stt_Default", 2, false, false, false);
            PutPicture(tab);
        } else {
            tab.layer.hide();
        }
    }
    if (isShown) {
        memcpy(&tab.layer.m_Matrix, &beside->m_Skeleton->GetWorldMtxArray()[beside->m_BoneIndex], sizeof(tab.layer.m_Matrix));
        game_ui::SetPlace(tab.layer, SHIFTS[WIN_MENU_SETTING] + STEP, 0.0f, 0.0f);
        if (tab.look != (s_IsOn ? 1 : 0)) {
            tab.look = s_IsOn ? 1 : 0;
            tab.layer.playAnim(s_IsOn ? "Tab_Stt_ToSelect" : "Tab_Stt_Default", 3, false, false, false);
        }
    }
    tab.layer.update();
});

}  // namespace

bool IsThere() {
    const WinWork& wp = g_WinWork;
    // (not in the lesson that shows the menu)
    return game_ui::IsStartMenuUp() && (wp.flags & WIN_HIDDEN) == 0 && wp.tabCount > 0 && wp.tabs[wp.tabCount - 1].menu == WIN_MENU_SETTING &&
           portLauncherBackAvailable() != 0 && GetTab().layer.m_Model != nullptr;
}

bool IsOn() { return s_IsOn; }

bool IsAt(f32 x, f32 y) {
    const gfx::lct::Locator* const beside = IsThere() ? GetSettingsTab() : nullptr;
    return beside != nullptr && y > LOWEST && fabsf(x - beside->m_WorldPos.GetX() - SHIFTS[WIN_MENU_SETTING] - STEP) <= REACH;
}

void Choose() { s_Wish = WISH_OPEN; }

f32 GetShift(s32 menu) { return IsThere() && menu >= 0 && menu < WIN_MENU_COUNT ? SHIFTS[menu] : 0.0f; }

}  // namespace leave_tab
}  // namespace pce

bool pce_RunLeaveTab(ui::hud::WinWork* wp, s32* outTurn) {
    using namespace pce;
    using namespace pce::leave_tab;
    if (!IsThere() || !IsSettingsOpen(wp) || wp->settingState != WIN_SETTING_STATE_PAGE) {
        s_IsOn = false;
        return false;
    }
    if (!s_IsOn && s_Wish == WISH_NONE) {
        return false;
    }
    if (!s_IsOn) {
        Light(true);
    }
    *outTurn = pce_RunPaperCutSettings(wp);  // (it is still seen, and leaves the buttons alone)
    if (*outTurn != 0 || wp->sheets[0].state != WIN_SHEET_STATE_SHOWN || game_ui::IsListOpen() || game_ui::IsSheetOpen()) {
        wp->menuText = "";  // (the list has its own words there: ours are written anew after it)
        return true;
    }
    const game_ui::Pointer pointer = game_ui::ReadPointer(1000.0f);
    const s32 pressed = pointer.isPress ? pce_FindStartMenuTab(wp, pointer.x, pointer.y) : -1;
    const bool isOpening = s_Wish == WISH_OPEN || (wp->trigger & WIN_KEY_A) != 0;
    s_Wish = WISH_NONE;
    if (isOpening) {
        game_ui::Play(game_ui::SOUND_CHOOSE);
        leave_list::Open();
        return true;
    }
    if ((wp->trigger & (WIN_KEY_B | WIN_KEY_CLOSE)) != 0 || pointer.isBack) {
        *outTurn = -2;
    } else if ((wp->trigger & WIN_KEY_R) != 0) {
        s_IsOn = false;
        *outTurn = 1;
    } else if ((wp->trigger & WIN_KEY_L) != 0 || (wp->stickRepeat & WIN_KEY_STICK_DOWN) != 0) {
        Light(false);
        wp->lockCount = 6;
        PlayTurn();
    } else if (pointer.isPress) {
        // Another tab, or the page under this one.
        Light(false);
        pce_PressStartMenuTab(pressed);
    } else {
        wp->flags &= ~WIN_CURSOR_HIDDEN;
        const gfx::lct::Locator* const beside = GetSettingsTab();
        winCursorPosSet(wp, math::Vec3(beside->m_WorldPos.GetX() + SHIFTS[WIN_MENU_SETTING] + STEP - 38.0f, 446.0f, 0.0f));
        game_ui::ShowHelp(paper_cut::ToGameText(portTrGame("Back to file select or the launcher, or quit Paper Cut. It asks first, and says if there is progress since your last save.")));
    }
    return true;
}

s32 pce_TurnToLeaveTab(ui::hud::WinWork* wp, s32 turn) {
    using namespace pce::leave_tab;
    if ((turn != 1 && turn != -1) || wp->lockCount > 1 || !IsThere()) {
        return turn;
    }
    if (turn == -1 && wp->tab == 0) {
        s_Wish = WISH_GO;  // (the Settings page comes under it)
        return turn;
    }
    if (turn == 1 && wp->tab == wp->tabCount - 1) {
        Light(true);
        wp->lockCount = 6;
        PlayTurn();
        return 0;
    }
    return turn;
}
