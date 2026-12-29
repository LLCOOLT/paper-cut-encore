// The pointer on the game's keyboard for a name (ui::hud::Keyboard): the key under it gets the finger, and a click types it.
#include <math.h>

#include "gfx/lct/locator.h"
#include "menu_mouse.h"
#include "pce/mouse.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "ui/hud/items.h"

namespace {

using namespace ui::hud;
using namespace pce::menu_mouse;

// Around the place where the finger points, in the units of the scene.
const f32 DECISION_WIDTH = 351.0f, DECISION_HEIGHT = 84.0f, DECISION_LEFT = 28.0f;

Spot GetKeySpot(KeyModel* key) {
    Spot spot;
    if (key != nullptr && !key->m_Layer.m_Parts.empty()) {
        if (const gfx::lct::Locator* const place = key->m_Layer.findLocator("Lct_C_")) {
            spot = {place->m_WorldPos.GetX(), place->m_WorldPos.GetY(), true};
        }
    }
    return spot;
}

/** How far apart two keys beside each other are; the finger points at a key a little left of its middle. */
f32 GetStep(Keyboard* keyboard) {
    const Spot here = GetKeySpot(keyboard->m_CursorKey);
    f32 step = 1.0e9f;
    for (KeyModel* key : keyboard->m_KeyModels) {
        const Spot there = GetKeySpot(key);
        const f32 away = fabsf(there.x - here.x);
        if (there.isThere && away > 20.0f && fabsf(there.y - here.y) < 5.0f) {
            step = fminf(step, away);
        }
    }
    return step < 1.0e8f ? step : 100.0f;
}

void PointAt(Keyboard* keyboard, const Spot& spot) {
    if (keyboard->m_Cursor.m_Model != nullptr) {
        keyboard->m_Cursor.m_Model->m_Translate = math::Vec3(spot.x, spot.y, 0.0f)._v;
    }
    snd::se::Play("", "SE_SYS_Keyboard_Cursor", snd::Fade(0.0f), 0.0f, 1.0f);
}

}  // namespace

void pce_PointKeyboard(Keyboard* keyboard) {
    const pce::input::Mouse* const mouse = TakeListPointer();
    if (keyboard->m_State == KEYBOARD_STATE_CONFIRM) {
        SetOnRow(true);  // (it asks whether the name is right: a click says yes, the right button goes back)
        return;
    }
    if (mouse == nullptr || !keyboard->m_Waited || keyboard->m_CursorKey == nullptr || keyboard->m_KeyboardLayer.m_Parts.empty()) {
        return;
    }
    SetOnRow(false);
    const Spot at = GetPointer(*mouse, keyboard->m_KeyboardLayer);
    if (!at.isThere) {
        return;
    }
    const nn::util::Vector3f& place = keyboard->m_KeyboardLayer.getLocatorPos("Lct_Btn_Decision", "Lct_C_");
    const Spot decision = {place.GetX(), place.GetY(), true};
    if (at.x >= decision.x - DECISION_LEFT && at.x <= decision.x + DECISION_WIDTH && fabsf(at.y - decision.y) <= DECISION_HEIGHT * 0.5f) {
        SetOnRow(true);
        if (keyboard->m_DecisionDir == 0) {
            keyboard->m_CursorKey->playAnim("Unit_Keyboard_Default");
            keyboard->m_DecisionDir = KEY_DIR_DOWN;  // (left downwards: up goes back to the key)
            keyboard->m_KeyboardLayer.playPartAnim("Lct_Btn_Decision", "Btn_Common_Keyboard_Select", 0, true, false, false);
            PointAt(keyboard, decision);
        }
        return;
    }
    const f32 step = GetStep(keyboard);
    KeyModel* nearest = nullptr;
    Spot spot;
    f32 least = step * 0.6f;
    for (KeyModel* key : keyboard->m_KeyModels) {
        const Spot there = GetKeySpot(key);
        const f32 away = there.isThere ? fmaxf(fabsf(there.x + step * 0.25f - at.x), fabsf(there.y - at.y)) : least;
        if (away < least) {
            least = away;
            nearest = key;
            spot = there;
        }
    }
    if (nearest == nullptr) {
        return;
    }
    SetOnRow(true);
    if (nearest == keyboard->m_CursorKey && keyboard->m_DecisionDir == 0) {
        return;
    }
    if (keyboard->m_DecisionDir != 0) {
        keyboard->m_DecisionDir = 0;
        keyboard->m_KeyboardLayer.playPartAnim("Lct_Btn_Decision", "Btn_Common_Keyboard_Default", 0, true, false, false);
    } else {
        keyboard->m_CursorKey->playAnim("Unit_Keyboard_Default");
    }
    keyboard->m_CursorKey = nearest;
    nearest->playAnim("Unit_Keyboard_Select");
    PointAt(keyboard, spot);
}
