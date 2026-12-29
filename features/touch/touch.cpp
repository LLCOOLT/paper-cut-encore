#include "touch.h"

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/settings.h"
#include "hud/hud.h"
#include "paper_cut/touch_game.h"
#include "pce/touch.h"
#include "port/touch_overlay.h"

namespace pce {
namespace touch {

void Update() {
    const int show = pce_GetOption("touch.show");
    input::SetTouchControlsOn(show != SHOW_NEVER);
    paper_cut::UpdateTouch();
    // It begins on the field or in a battle, so that the menu isn't what is seen while the controls are moved.
    if (pce_GetOption("touch.move") != 0 && (hud::IsInBattle() || features::IsFieldFree())) {
        features::SetSetting("touch.move", 0);
        if (show != SHOW_NEVER) {
            portTouchEditLayout();
        }
    }
}

}  // namespace touch
}  // namespace pce

// The controls were drawn on the hud here once. They are Paper Cut's own now (features/paper_cut/touch_game.cpp), which also
// reach beside the picture.
void pce_PaintTouchHud(pce::hud::Canvas&) {}
