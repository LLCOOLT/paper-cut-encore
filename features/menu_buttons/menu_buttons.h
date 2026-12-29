#pragma once
// The controller's buttons for confirm and back while a menu is up.

namespace pce {
namespace input {
struct Controls;
}

namespace menu_buttons {

/** Whether a menu, a list in a message or the choice of a command in a battle is up. */
bool IsMenuUp();

/** Gives the game's A and B other buttons of the controller while a menu is up. */
void Apply(input::Controls* controls);

}  // namespace menu_buttons
}  // namespace pce

/** A menu that the game's flags don't tell of has read the buttons in this frame. */
void pce_MenuFrame();
