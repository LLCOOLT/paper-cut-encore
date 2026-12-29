// The page that isn't a list (sheets.h): loads it, slides it in on the menu's own window over the darkened picture, gives it the
// controller, the mouse and the fingers, and takes it away again.
#include <algorithm>
#include <memory>
#include <utility>

#include "framework/kit.h"
#include "gfx/anim/anim_set.h"
#include "gfx/scene_obj.h"
#include "hud/keys.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "sheets.h"
#include "ui/hud/items.h"
#include "ui/hud/hud.h"
#include "ui/manager.h"
#include "wld/gfx_obj.h"
#include "wld/manager.h"

namespace pce {
namespace game_ui {
namespace {

enum Step { STEP_NONE, STEP_WAIT, STEP_LOAD, STEP_IN, STEP_RUN, STEP_OUT, STEP_LET_GO };

struct Open {
    std::unique_ptr<Sheet> sheet;
    std::unique_ptr<ui::Layer> window, fade;
    Layouts layouts;
    Step step = STEP_NONE;
    bool isOverList = false;
    bool isClosing = false;
    f32 z = 0.0f;
};

/** Never destroyed: at the end of the game its layouts would ask for managers that are gone. */
Open& GetOpen() {
    static Open* const s_Open = new Open();
    return *s_Open;
}

u32 s_Held = ~0u, s_Pressed = 0;
int s_HeldFrames = 0;
f32 s_StickX = 0.0f, s_StickY = 0.0f;

u32 ReadKeys(const input::PlayerState& pad) {
    const int FAR = 16000;
    const struct {
        u64 button;
        bool isPushed;
        u32 key;
    } keys[] = {{input::Button_Up, pad.leftY > FAR, SHEET_UP},          {input::Button_Down, pad.leftY < -FAR, SHEET_DOWN},
                {input::Button_Left, pad.leftX < -FAR, SHEET_LEFT},     {input::Button_Right, pad.leftX > FAR, SHEET_RIGHT},
                {input::Button_A, false, SHEET_A},                      {input::Button_B | input::Button_Plus, false, SHEET_B},
                {input::Button_X, false, SHEET_X},                      {input::Button_Y, false, SHEET_Y},
                {input::Button_L | input::Button_ZL, false, SHEET_L},   {input::Button_R | input::Button_ZR, false, SHEET_R}};
    u32 held = 0;
    for (const auto& key : keys) {
        held |= (pad.buttons & key.button) != 0 || key.isPushed ? key.key : 0;
    }
    return held;
}

keys::Filter s_Filter([] { return GetOpen().step >= STEP_LOAD && IsSheetOnTop(); }, [](input::PlayerState& pad) {
    const u32 held = ReadKeys(pad);
    s_Pressed |= held & ~s_Held;
    const u32 directions = SHEET_UP | SHEET_DOWN | SHEET_LEFT | SHEET_RIGHT;
    s_HeldFrames = held == s_Held && (held & directions) != 0 ? s_HeldFrames + 1 : 0;
    if (s_HeldFrames >= 12 && s_HeldFrames % 4 == 0) {
        s_Pressed |= held & directions;  // (as in the game's menus; 30 frames are a second)
    }
    s_Held = held;
    s_StickX = static_cast<f32>(pad.leftX) / input::STICK_MAX;
    s_StickY = static_cast<f32>(pad.leftY) / input::STICK_MAX;
    if ((held & directions) != 0 && s_StickX * s_StickX + s_StickY * s_StickY < 0.1f) {
        s_StickX = (held & SHEET_LEFT) != 0 ? -1.0f : (held & SHEET_RIGHT) != 0 ? 1.0f : 0.0f;
        s_StickY = (held & SHEET_DOWN) != 0 ? -1.0f : (held & SHEET_UP) != 0 ? 1.0f : 0.0f;
    }
    keys::KeepAll(pad);
});

/** The help window with a text of ours stands over the sheet and a list on it; with the game's own text it stays where it was. */
void PlaceHelp(f32 z, bool isUp) {
    static bool s_IsUp = false;
    static f32 s_Before = 0.0f;
    ui::hud::Explain* const help = ui::g_Manager != nullptr ? ui::g_Manager->m_Explain : nullptr;
    if (help == nullptr || !help->m_LayoutReady || help->m_Layer.m_Model == nullptr) {
        s_IsUp = false;
        return;
    }
    nn::util::Vector3f& place = reinterpret_cast<nn::util::Vector3f&>(help->m_Layer.m_Model->m_Translate);
    isUp = isUp && help->m_Shown && help->m_Texts[0].compare(0, 11, "pc_game_ui_") == 0;
    if (isUp && !s_IsUp) {
        s_Before = place.GetZ();
    }
    if (isUp) {
        place.SetZ(z + 250.0f);
    } else if (s_IsUp) {
        place.SetZ(s_Before);
    }
    s_IsUp = isUp;
}

bool IsAnimEnd(ui::Layer& layer) {
    const ::gfx::ModelAnimSet* const set = layer.m_Model != nullptr && layer.m_Model->m_Obj != nullptr ? layer.m_Model->m_Obj->m_AnimSet.get() : nullptr;
    ::gfx::ModelAnim* const anim = set != nullptr && !set->m_Anims.empty() ? set->m_Anims[0].get() : nullptr;
    return anim == nullptr || anim->isEnd();
}

bool Load(Open& open) {
    open.window = std::make_unique<ui::Layer>();
    open.fade = std::make_unique<ui::Layer>();
    if (!open.layouts.add(open.window.get(), "Wdw_Common") || !open.layouts.add(open.fade.get(), "Fade") ||
        !open.sheet->load(&open.layouts, open.window.get())) {
        open.layouts.release();
        return false;
    }
    return true;
}

void Release(Open& open) {
    PlaceHelp(0.0f, false);
    open.sheet->closed();
    open.layouts.release();
    open.sheet.reset();
    open.window.reset();
    open.fade.reset();
    if (!IsListOpen()) {
        input::SetOverlayMenuOpen(false);
    }
}

void Update() {
    Open& open = GetOpen();
    if (open.step == STEP_NONE) {
        return;
    }
    if (!IsSheetOnTop()) {  // (what a list over it was left with is no press)
        s_Held = ~0u;
        s_Pressed = 0;
    }
    if (open.step >= STEP_LOAD && open.step < STEP_LET_GO) {
        input::SetOverlayMenuOpen(true);
    }
    switch (open.step) {
    case STEP_WAIT:
        if (open.isClosing) {
            open.sheet.reset();
            open.step = STEP_NONE;
            return;
        }
        if (GetScene() == nullptr || !(IsListOpen() ? IsListShown() : TakeField() || open.sheet->isForAnyMoment())) {
            return;
        }
        s_Held = ~0u;
        s_Pressed = 0;
        if (!Load(open)) {
            open.sheet.reset();
            open.step = STEP_NONE;
            return;
        }
        open.step = STEP_LOAD;
        input::ClearTouchPointers();
        input::TakeMouse();
        return;
    case STEP_LOAD:
        if (!open.layouts.isBuilt()) {
            return;
        }
        open.z = GetPageDepth(open.isOverList);
        open.window->show();
        SetPlace(*open.window, 0.0f, 0.0f, open.z);
        open.window->playAnim("Wdw_Common_In", 0, false, false, false);
        open.fade->show();
        SetPlace(*open.fade, 0.0f, 0.0f, open.z - 1.0f, 2.0f, 2.0f);  // (a wide screen's sides too)
        open.fade->playAnim("Fade_Thin_Black_In", 0, false, false, false);
        Play(SOUND_OPEN);
        open.sheet->open();
        open.step = STEP_IN;
        break;
    case STEP_IN:
        if (IsAnimEnd(*open.window)) {
            open.step = STEP_RUN;
            s_Pressed = 0;
        }
        break;
    case STEP_RUN:
        if (!open.isClosing && IsSheetOnTop()) {
            SheetInput input;
            input.pressed = std::exchange(s_Pressed, 0);
            input.stickX = s_StickX;
            input.stickY = s_StickY;
            input.pointer = ReadPointer(input.step);
            open.sheet->work(input);
        }
        if (open.isClosing) {
            Play(SOUND_CLOSE);
            HideHelp();
            open.window->playAnim("Wdw_Common_Out", 0, false, false, false);
            open.fade->playAnim("Fade_Thin_Black_Out", 0, false, false, false);
            open.step = STEP_OUT;
        }
        break;
    case STEP_OUT:
        if (IsAnimEnd(*open.window)) {
            Release(open);
            open.step = STEP_LET_GO;
        }
        break;
    case STEP_LET_GO:
        // What closed it is still held: whoever is under it gets the buttons once it is up again.
        if (s_Held == 0) {
            open.step = STEP_NONE;
        }
        return;
    default:
        break;
    }
    if (open.step >= STEP_IN && open.step < STEP_LET_GO) {
        open.sheet->draw(open.z);
        PlaceHelp(open.z, true);
        open.fade->update();
        open.window->update();
    }
}
features::EachFrame s_Frame(Update);

/**
 * A battle's names, hands and hints are in a scene of their own, which is drawn after that of the menus: they would lie over a page.
 * So they are away as long as one is up.
 */
void HideBattle() {
    static bool s_IsHidden = false;
    const bool isUp = (GetOpen().step >= STEP_IN && GetOpen().step < STEP_LET_GO) || IsListOpen();
    if ((!isUp && !s_IsHidden) || GetScene() == nullptr) {
        return;
    }
    gfx::SceneObj* const scene = g_Wld->m_GfxObj->m_Scenes[1].m_SceneObj2d;
    if (scene != nullptr) {
        scene->m_HideFlags = isUp ? scene->m_HideFlags | gfx::RenderObj::HIDE_BY_LAYER : scene->m_HideFlags & ~gfx::RenderObj::HIDE_BY_LAYER;
    }
    s_IsHidden = isUp;
}
features::EachFrame s_Battle(HideBattle);

SceneEnd s_SceneEnd([] {
    Open& open = GetOpen();
    if (open.step > STEP_WAIT && open.step < STEP_LET_GO) {
        Release(open);
        open.step = STEP_LET_GO;
    }
});

}  // namespace

void OpenSheet(std::unique_ptr<Sheet> sheet) {
    Open& open = GetOpen();
    if (open.step > STEP_WAIT && open.step < STEP_LET_GO) {
        Release(open);
    }
    HideHelp();
    open.sheet = std::move(sheet);
    open.isOverList = IsListOpen();
    open.isClosing = false;
    open.step = STEP_WAIT;
}

void CloseSheet() { GetOpen().isClosing = true; }
bool IsSheetOpen() { return GetOpen().step != STEP_NONE; }
bool IsSheetOnTop() { return IsSheetOpen() && (GetOpen().isOverList || !IsListOpen()); }

f32 GetPageDepth(bool isOverOther) {
    // Over all that the game itself may have open under it: its lists' hands, messages and help stand up to 170, the Start
    // menu's, the title's and the file select's parts further up.
    return MENU_TOP + (isOverOther ? 150.0f : 0.0f);
}

}  // namespace game_ui
}  // namespace pce
