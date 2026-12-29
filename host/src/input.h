#pragma once

#include <stdint.h>

namespace pce {
namespace host {

/** Starts the thread that reads the keyboard and the controllers. */
void StartInput();

/** Holds B for a moment, for Android's Back. */
void TapBack();

/** What a controller holds: its own buttons by the bits of pce::input::Button, and its sticks up to STICK_MAX. */
struct Pad {
    uint32_t buttons;
    int32_t leftX, leftY, rightX, rightY;
    int32_t raw[4];  // the same without the play taken off
    int32_t triggers[2] = {-1, -1};  // how far each is pressed, up to STICK_MAX; -1: it only knows whether
};

/** A stick's value of -32767 to 32767 without its centre's play, over the full range. */
int32_t FromStick(int value, int play);

}  // namespace host
}  // namespace pce
