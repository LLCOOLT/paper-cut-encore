#pragma once
// A controller as SDL knows it, for the host and for the pages (features/paper_cut/controllers_pads.cpp).

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_guid.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>

#include <string>
#include <utility>

namespace pce {
namespace input {

/**
 * On a Nintendo controller A is on the right and B at the bottom, and the game tells the player to press A, not "the bottom one". SDL
 * goes by the place, so here the two change places in its description of the controller, as X and Y do: from then on all that asks
 * SDL has the button with the letter. The others stay as they are; a PlayStation's has no letters and goes by the place.
 */
inline void FollowLetters(SDL_Gamepad* pad) {
    // SDL keeps one description for all controllers of a kind, until it is ended.
    char guid[33] = "";
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(SDL_GetGamepadID(pad)), guid, sizeof(guid));
    const std::string done = std::string("pce.letters.") + guid;
    if (SDL_GetBooleanProperty(SDL_GetGlobalProperties(), done.c_str(), false)) {
        return;
    }
    SDL_SetBooleanProperty(SDL_GetGlobalProperties(), done.c_str(), true);
    char* text = SDL_GetGamepadButtonLabel(pad, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_B ? SDL_GetGamepadMapping(pad) : nullptr;
    if (text == nullptr) {
        return;
    }
    std::string mapping = std::string(",") + text;
    SDL_free(text);
    const auto swap = [&mapping](const char* one, const char* other) {
        const size_t a = mapping.find(one), b = mapping.find(other);
        if (a != std::string::npos && b != std::string::npos) {
            std::swap(mapping[a + 1], mapping[b + 1]);
        }
    };
    swap(",a:", ",b:");
    swap(",x:", ",y:");
    SDL_SetGamepadMapping(SDL_GetGamepadID(pad), mapping.c_str() + 1);
}

}  // namespace input
}  // namespace pce
