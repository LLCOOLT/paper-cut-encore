// Paper Cut's "Text speed" and "Faster text outside battle" on this game's messages.

#include <algorithm>

#include "framework/kit.h"
#include "gfx/anim/anim_set.h"

#include "msg/manager.h"
#include "msg/message.h"
#include "paper_cut/comfort_setting.h"
#include "wld/fld/manager.h"

namespace {

using msg::Message;

const pce::paper_cut::Setting s_Speed("text_speed"), s_FastField("fast_field_text");

const f32 FIELD_PACE = 3.0f;
const f32 FIELD_WINDOW_SPEED = 2.0f;
// The frames after the key, and before it counts; the game's are 5 and 5 (msg::Manager).
const s32 OWN_KEY_FRAMES = 5;
const s32 FIELD_KEY_FRAMES = 1;

bool IsFasterField() { return s_FastField.IsOn() && !wld::fld::g_IsInBattle; }

pce::features::EachFrame s_Frame([] {
    if (msg::g_Manager == nullptr) {
        return;
    }
    static bool s_WasOn = false;
    const bool isOn = IsFasterField();
    if (isOn || s_WasOn) {
        msg::g_Manager->m_KeyDelayFrame = msg::g_Manager->m_KeyLockFrames = isOn ? FIELD_KEY_FRAMES : OWN_KEY_FRAMES;
    }
    s_WasOn = isOn;
    if (!isOn) {
        return;
    }
    for (auto& message : msg::g_Manager->m_Messages) {
        if ((message.m_State == Message::STATE_OPEN_WAIT || message.m_State == Message::STATE_CLOSE_WAIT) &&
            message.m_Model != nullptr) {
            // The next animation of the window comes with a speed of its own.
            const gfx::ModelAnimSet* const set = message.m_Model->m_AnimSet;
            if (gfx::ModelAnim* anim = set != nullptr && !set->m_Anims.empty() ? set->m_Anims[0].get() : nullptr) {
                anim->m_Speed = FIELD_WINDOW_SPEED;
            }
        } else if (message.m_State == Message::STATE_NEXT_PAGE) {
            message.m_ScrollFrame = std::min(message.m_ScrollFrame + 1.0f, message.m_ScrollFrames);
        }
    }
});

}  // namespace

bool pce_RacesText();  // features/skip_scenes

/** How many times as fast the message prints now; `*isAtOnce`: the page appears whole. What people murmur in passing stays. */
f32 pce_GetTextPace(const Message& message, bool* isAtOnce) {
    if (message.isSmallTalk()) {
        return 1.0f;
    }
    static const f32 PACES[] = {1.0f, 2.0f, 4.0f, 4.0f};
    const s32 speed = std::clamp<s32>(s_Speed.Get(), 0, 3);
    *isAtOnce = (speed == 3 && !message.m_SkipLocked) || pce_RacesText();
    return PACES[speed] * (IsFasterField() ? FIELD_PACE : 1.0f);
}
