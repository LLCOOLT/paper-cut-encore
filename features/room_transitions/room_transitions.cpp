#include "room_transitions/room_transitions.h"

#include <string.h>

#include <algorithm>
#include <string>

#include "fade/fade.h"
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "pce/finish.h"
#include "snd/fade.h"
#include "snd/manager.h"
#include "snd/snd.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

namespace pce {
namespace room_transitions {

namespace {

const paper_cut::Setting s_Kind("page_turn");
const paper_cut::Setting s_IsCalm("calm_camera");

/** The game's frames, 30 in a second, that a page takes to leave. */
const s32 LEAVING_FRAMES = 24;
/** So long the old picture waits for the next room at most; then something else happened than a change of rooms. */
const s32 HOLDING_FRAMES = 30 * 20;

enum State { STATE_NONE, STATE_HOLDS, STATE_LEAVES };
State s_State = STATE_NONE;
s32 s_Frames = 0;
gfx::Page s_Page = gfx::PAGE_NONE;

/** Whether Mario is on his way out of a room, by a link that leads to another one or back into this one. */
bool IsLeavingRoom() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    if (!hud::IsInGame() || field->m_MaplinkManager == nullptr) {
        return false;
    }
    // The script of the way out runs at once, before the manager has made its first step.
    if ((field->m_MaplinkManager->m_Flags & wld::fld::maplink::Manager::FLAG_EXIT) != 0) {
        return true;
    }
    const s32 step = field->m_MaplinkManager->m_Step;
    return step >= wld::fld::maplink::Manager::STEP_EXIT_START && step <= wld::fld::maplink::Manager::STEP_EXIT_END;
}

void Start(State state) {
    if (state == STATE_LEAVES && s_State == STATE_HOLDS && snd::Manager::s_Instance != nullptr) {
        // The GameCube game plays a page's sound with its turned page; this is the one of this game's own books.
        snd::se::Play("", "SE_SYS_Menu_Book_Page_Next", snd::Fade(0.0f), 0.0f, 1.0f);
    }
    s_State = state;
    s_Frames = 0;
}

/** The plain black fade, or the closing and opening pipe that stands in its place for a way through a pipe. */
bool IsWay(const char* name, const char* end) {
    const std::string whole = name;
    const std::string last = std::string("_") + end;
    const bool isPipe = whole.compare(0, 10, "OFF_dokan_") == 0 && whole.size() > last.size() && whole.compare(whole.size() - last.size(), last.size(), last) == 0;
    return isPipe || whole == "black" + last;
}

hud::Updater s_Updater([] {
    if (s_State == STATE_NONE) {
        return;
    }
    s_Frames++;
    if (s_State == STATE_HOLDS && (s_Frames > HOLDING_FRAMES || !hud::IsInGame() || hud::IsInBattle())) {
        Start(STATE_LEAVES);
    }
    f32 progress = 0.0f;
    if (s_State == STATE_LEAVES) {
        const f32 t = std::min(static_cast<f32>(s_Frames) / LEAVING_FRAMES, 1.0f);
        progress = t * t * (3.0f - 2.0f * t);
        if (s_Frames >= LEAVING_FRAMES) {
            s_State = STATE_NONE;
        }
    }
    gfx::SetPage(s_State == STATE_NONE ? gfx::PAGE_NONE : s_Page, progress);
});

}  // namespace

s32 OnFade(u32 channel, const char* name, s32 milliseconds) {
    if (channel != fade::CH_Field) {
        return milliseconds;
    }
    if (s_State == STATE_HOLDS) {
        // Many fades that show the scene have other names than "_in", so their kind is asked.
        const fade::FadeData* data = fade::g_Manager->findData(name);
        if (data != nullptr && strcmp(data->m_Type, "FADE_IN") == 0) {
            Start(STATE_LEAVES);
            // The next room is already there under the page.
            return IsWay(name, "in") ? 0 : milliseconds;
        }
        return milliseconds;
    }
    // Who wants a calm camera gets the plain fade.
    const s32 kind = s_IsCalm.IsOn() ? 0 : s_Kind.Get();
    if (kind <= 0 || kind > 3 || !IsWay(name, "out") || !IsLeavingRoom()) {
        return milliseconds;
    }
    s_Page = static_cast<gfx::Page>(kind);
    Start(STATE_HOLDS);
    gfx::KeepPicture();
    gfx::SetPage(s_Page, 0.0f);
    return milliseconds;
}

}  // namespace room_transitions
}  // namespace pce
