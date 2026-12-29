#pragma once
// Player 1's buttons on their way to the game, for features that hold a button for the player, press one, or keep them all
// for a window of their own.
//
//   static keys::Filter s_Filter([] { return pce_GetOption("my_feature.holds") != 0; }, [](input::PlayerState& pad) {
//       pad.buttons |= input::Button_A;
//   });
//
// While no filter is on, the game gets what the controller gives, untouched. A battle that plays itself is not filtered.

#include <functional>

#include "pce/input.h"

namespace pce {
namespace keys {

class Filter {
public:
    /** `change` is called once in each frame in which `isOn` says yes. */
    Filter(std::function<bool()> isOn, std::function<void(input::PlayerState&)> change, const char* file = __builtin_FILE());
};

/**
 * For a loop that reads the controller without a frame of the game: the next reading is that of a new frame. Otherwise a
 * filter that is on would give the same buttons for ever.
 */
void NextFrame();

/** Keeps every button and both sticks from the game. */
void KeepAll(input::PlayerState& pad);

/** Which of the buttons that are down now were not in the frame before; to be called once a frame. */
class Presses {
public:
    uint32_t update(uint32_t buttons) {
        const uint32_t pressed = buttons & ~m_Before;
        m_Before = buttons;
        return pressed;
    }

private:
    uint32_t m_Before = ~0u;  // what is held at the start is no press
};

}  // namespace keys
}  // namespace pce
