#pragma once
// A scene of another player's game seen in this one (features/paper_cut/online_scene.cpp). What is said and chosen in the
// host's scene is told to the others, whose windows then follow the host's instead of their own buttons.

#include <string>

#include "math/vector.h"
#include "msg/pm2.h"
#include "types.h"

namespace gfx {
namespace cam {
class View;
}
}  // namespace gfx
namespace ui {
namespace hud {
class Selector;
}
}  // namespace ui

/** What PrintCore, AddCore and AddInsertCore, and SelectCore were asked for in their first call. `window`: the slot they took. */
struct pce_ToldPrint {
    s32 window, kind, index;
    u32 toge;
    const math::Vec3* pos;
    const char* label;
    const char* speaker;
    const msg::pm2::PrintValues* values;
    const char* voice;
    const char* talk;
    const char* stay;
    f32 voicePan;
};
void pce_TellPrint(const pce_ToldPrint& print);
void pce_TellAdd(s32 window, s32 kind, const char* label, const msg::pm2::WindowParam* param);
void pce_TellSelect(s32 window, s32 kind, const char* label, s32 cursor, const msg::pm2::WindowParam* param, const math::Vec3* pos);

/** Whether the message goes on: `isKey`, the player's button, or in a told window the host's. */
bool pce_GoesOn(const msg::Message& message, bool isKey);
/** Whether the window `window` is one of the host's; its message says then when it goes on. */
bool pce_IsToldWindow(s32 window);
/** Sets the cursor of a told choice where the host's is; `trigger` gets the button that decides once the host has decided. */
void pce_FollowChoice(ui::hud::Selector* selector, u32* trigger);

/** The camera of the picture, once it is where this game has it. */
void pce_FollowView(gfx::cam::View* view);
/** The picture goes dark, or gets the bars of a scene (fade::Manager::run). */
void pce_TellFade(u32 channel, const char* name, s32 msec, const math::Vec3& center);
