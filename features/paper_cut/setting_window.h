#pragma once
// Paper Cut's small Options window (setting_window.cpp; its functions are port/pou.h's).

namespace pce {
namespace paper_cut {

/** Whether a finger at this place of the picture (0 to 1, y down) is on something that opens its options. */
bool IsOptionSpot(float x, float y);

}  // namespace paper_cut
}  // namespace pce
