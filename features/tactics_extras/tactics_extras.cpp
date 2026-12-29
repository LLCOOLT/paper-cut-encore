// Interactive Paper Cut Battle Tactics action bar (Retry, Battle Badges, Log, Settings) during combat.
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "game_ui/sheets.h"
#include "hud/hud.h"
#include "paper_cut/settings_tab.h"
#include "paper_cut/touch_game.h"
#include "pce/mouse.h"
#include "pouch/pouch.h"

namespace pce {
namespace tactics_extras {
namespace {

struct Btn {
    f32 x, y, w, h;
    const char16_t* label;
    int action;  // 0=settings, 3=modes
    bool hit(f32 px, f32 py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};

const Btn kBtns[] = {
    {960.0f, 16.0f, 164.0f, 40.0f, u"Settings", 0},
    {1136.0f, 16.0f, 164.0f, 40.0f, u"Modes", 3},
};

void Trigger(int action) {
    if (action == 0) {
        pce_OpenPaperCutSettings(nullptr, nullptr);
    } else if (action == 3) {
        pce_OpenPaperCutSettings("Modes", nullptr);
    }
}

void Update() {
    if (pce_GetOption("tactics_extras.on") == 0 || !hud::IsInBattle() || game_ui::IsSheetOpen()) {
        return;
    }
    for (const Btn& b : kBtns) {
        if (paper_cut::TakeTapIn(b.x, b.y, b.w, b.h)) {
            Trigger(b.action);
            return;
        }
    }
    const input::Mouse m = input::TakeMouse();
    if (m.clicks[input::Mouse_Left] > 0 && m.isOverPicture) {
        const f32 px = (m.x * 0.5f + 0.5f) * hud::WIDTH;
        const f32 py = (0.5f - m.y * 0.5f) * hud::HEIGHT;
        for (const Btn& b : kBtns) {
            if (b.hit(px, py)) {
                Trigger(b.action);
                return;
            }
        }
    }
}

hud::Updater s_Updater(Update);

void Paint(hud::Canvas& canvas) {
    if (pce_GetOption("tactics_extras.on") == 0 || !hud::IsInBattle() || game_ui::IsSheetOpen() || pouch::g_PouchData == nullptr) {
        return;
    }
    for (const Btn& b : kBtns) {
        // The white paper of the game's own long buttons, with its shadow round it.
        const f32 scale = b.h / 80.0f;
        const std::string paper = "cmn/Btn_Select_SoundGallery/Btn_Select_L_Default.0";
        const f32 edge = 15.0f * scale, end = 40.0f * scale, top = b.y - 2.0f * scale, height = 110.0f * scale;
        canvas.picture(b.x - edge, top, end, height, paper + "@0,0,40,110");
        canvas.picture(b.x - edge + end, top, b.w + 2.0f * (edge - end), height, paper + "@40,0,370,110");
        canvas.picture(b.x + b.w + edge - end, top, end, height, paper + "@410,0,40,110");
        hud::TextStyle s;
        s.size = 20.0f;
        s.align = hud::ALIGN_CENTER;
        s.color = hud::INK;
        canvas.text(b.x + b.w * 0.5f, b.y + 8.0f, b.label, s);
    }
}

hud::Painter s_Painter(Paint);

}  // namespace
}  // namespace tactics_extras
}  // namespace pce
