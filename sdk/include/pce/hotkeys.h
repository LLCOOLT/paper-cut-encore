#pragma once
// Keys of the keyboard that no button of the console stands for. May be asked from any thread.

namespace pce {
namespace input {

/**
 * Whether the key is held while the game's window is in front. The numbers are Windows' (F1 is 0x70, letters and digits
 * are their capitals). False on other systems.
 *
 * PCE_KEYS plays keys for tests: "12.5:0x74 20-23:0x52" holds each for a tenth of a second at that time, or for the
 * stretch.
 */
bool IsKeyHeld(int key);

}  // namespace input
}  // namespace pce
