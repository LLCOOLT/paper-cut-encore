// The rows "Menu confirm" and "Menu back": which button does it in every menu (port/menu_buttons.h keeps the places and
// features/menu_buttons plays by them). Paper Cut has them on its Bindings page.
#include "framework/kit.h"
#include "port/menu_buttons.h"
#include "port/settings.h"

namespace {

const char* const PLACES[] = {"As the controller has it", "{SOUTH}", "{EAST}", "{WEST}"};
const int PLACE_COUNT = 4;

struct Row {
    int role;
    int* value;  // a place in PLACES
    int last;
};

int* Declare(const char* key, const char* name, const char* help) {
    int* const value = portSettingsDeclare(key, 0, 0, PLACE_COUNT - 1);
    portSettingsAddChoice("Controls", name, help, 0, key, PLACES, PLACE_COUNT, "confirm accept back cancel a b button menus swap");
    return value;
}

Row s_Rows[] = {
    {PORT_MENU_CONFIRM, Declare("menu_confirm_choice", "Menu confirm", "The button that chooses in every menu. Picking the other row's button swaps the two."), -1},
    {PORT_MENU_BACK, Declare("menu_back_choice", "Menu back", "The button that goes back in every menu. Picking the other row's button swaps the two."), -1},
};

// (the places are what counts: a preset or the other row may change them, too)
pce::features::EachFrame s_Frame([] {
    for (Row& row : s_Rows) {
        if (row.last >= 0 && *row.value != row.last) {
            portMenuSetPlace(row.role, *row.value - 1);
        }
    }
    for (Row& row : s_Rows) {
        row.last = *row.value = portMenuChosenPlace(row.role) + 1;
    }
});

}  // namespace
