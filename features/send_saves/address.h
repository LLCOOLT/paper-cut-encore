#pragma once
#include <string>

namespace pce {
namespace send_saves {

/** This computer's address on the player's own network, such as "192.168.1.5"; empty without a network. */
std::string GetOwnAddress();

}  // namespace send_saves
}  // namespace pce
