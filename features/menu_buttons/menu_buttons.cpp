#include "menu_buttons.h"

#include <utility>

#include "bindings/bindings.h"
#include "paper_cut/comfort_setting.h"
#include "pce/controls.h"
#include "sys/system.h"

namespace pce {
namespace menu_buttons {
namespace {

u32 s_LastFrame = 0;  // of a menu that said so itself

const paper_cut::Setting s_Confirm("menu_confirm_pad"), s_Back("menu_back_pad"), s_Swap("menu_swap_confirm");

/** The place in input::Button that was chosen: bottom, right and left, as Paper Cut counts them too; -1 is the controller's own. */
int GetChosen(const paper_cut::Setting& place, int own) { return place.Get() >= 0 ? place.Get() : own; }

}  // namespace

bool IsMenuUp() {
    return (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_MENU) != 0 || (s_LastFrame != 0 && bindings::GetFrame() - s_LastFrame <= 2);
}

void Apply(input::Controls* controls) {
    const bool isAsked = s_Confirm.Get() >= 0 || s_Back.Get() >= 0 || s_Swap.IsOn();
    if (!isAsked || !IsMenuUp()) {
        return;
    }
    const int oldConfirm = controls->buttons[0], oldBack = controls->buttons[1];
    int confirm = GetChosen(s_Confirm, oldConfirm), back = GetChosen(s_Back, oldBack);
    if (confirm == back) {
        // Both on one button would leave no way out: the other one is the one that is left over.
        back = confirm == oldBack ? oldConfirm : oldBack;
    }
    if (s_Swap.IsOn()) {
        std::swap(confirm, back);
    }
    // A button that was another one of the game's gives that one a place that has become free.
    int freed[] = {oldConfirm, oldBack};
    for (int i = 2; i < input::BUTTON_COUNT; i++) {
        if (controls->buttons[i] < 0 || (controls->buttons[i] != confirm && controls->buttons[i] != back)) {
            continue;
        }
        int next = -1;
        for (int& place : freed) {
            if (next < 0 && place != confirm && place != back) {
                std::swap(next, place);
            }
        }
        controls->buttons[i] = static_cast<int8_t>(next);
    }
    controls->buttons[0] = static_cast<int8_t>(confirm);
    controls->buttons[1] = static_cast<int8_t>(back);
}

}  // namespace menu_buttons
}  // namespace pce

void pce_MenuFrame() { pce::menu_buttons::s_LastFrame = pce::bindings::GetFrame(); }
