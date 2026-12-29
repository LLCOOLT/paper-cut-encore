// A controller's confirm, back and third face buttons in Paper Cut's menus (SDL_GamepadButton), the player's own choice
// and Swap confirm and back counted in (features/menu_buttons_ui.cpp), for a game's own menu layer over its buttons.
#pragma once

#include <SDL3/SDL.h>

struct PortMenuRoles {
  int confirm = SDL_GAMEPAD_BUTTON_SOUTH, back = SDL_GAMEPAD_BUTTON_EAST, third = SDL_GAMEPAD_BUTTON_WEST;
};
PortMenuRoles portMenuRolesOf(SDL_Gamepad* p); // (nullptr: any controller's)
