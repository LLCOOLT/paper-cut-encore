#pragma once
// The tower climbed by everybody in a room (together.cpp).

namespace pce {
namespace paper_tower {

/** Whether the climb that is about to be asked for is the room's: the host's, or a guest's after him. */
bool IsRoomClimb();
/** The host climbs the tower of this seed; the others come along. Nothing outside of a room. */
void TellClimb(unsigned seed);

}  // namespace paper_tower
}  // namespace pce
