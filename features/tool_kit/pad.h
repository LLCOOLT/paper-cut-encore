#pragma once
// The controller between the player and the game: what a tool does to the buttons and sticks before the game sees them, the
// controller as it really is, and keys of the keyboard. Everything is for the main thread.

#include "types.h"

namespace pce {
namespace tools {

/** Player 1's controller in one frame of the game. */
struct Pad {
    u32 hold = 0;  // hid::PAD_*
    f32 sticks[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // left x and y, right x and y, -1 to 1
};

/** The order the filters run in: each gets what the one before it left. */
enum PadOrder { PAD_ORDER_KEYS, PAD_ORDER_LAG, PAD_ORDER_REPLAY };

/** A global object of this type has `filter` called once a frame with what the player holds; what it leaves is what the game gets. */
struct PadFilter {
    PadFilter(PadOrder order, void (*filter)(Pad* pad));
};

/** The controller as it is at this moment, past the filters. It also works while the game is held. */
Pad ReadPlayersPad();

/** Whether the key (a virtual key of Windows) is down and the game's window is in front. */
bool IsKeyDown(int key);

/** Says when a key or a combination of buttons goes down. */
class Press {
public:
    bool update(bool isDown) {
        const bool isNew = isDown && !m_WasDown;
        m_WasDown = isDown;
        return isNew;
    }

private:
    bool m_WasDown = true;  // what is held at the beginning does not count
};

}  // namespace tools
}  // namespace pce
