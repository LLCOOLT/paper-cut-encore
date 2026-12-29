#pragma once
// A test of everything that reads what another player sends: pieces of the messages that arrive are cut or changed.

#include <vector>

#include "net/room.h"

namespace pce {
namespace online {

/** So many broken copies are made of every message that comes; 0, as always outside of tests: none. */
void SetGarble(int copies);
/** The broken copies of `message`, to be read before it. */
std::vector<Room::Message> Garble(const Room::Message& message);

}  // namespace online
}  // namespace pce
