#pragma once
// What Paper Mario 64 adds to the Spin Dash (linked_spin.cpp).
#include <string>

namespace linked {

/** Mario spins across the field now. */
bool IsSpinning();
/** He wears Speedy Spin: his dash is faster and longer. */
bool HasSpeedySpin();
/** The animation of Paper Mario 64's Mario for it, by the badges he wears: a row of his first sprite. */
int GetSpinRow();
/** That game's sound of it, by the badges. */
const char* GetSpinSound();

}  // namespace linked
