#pragma once

#include <string>

#include "types.h"

namespace pce {
namespace luigi_clips {

/** Luigi's own clip for one of Mario's moments ("FLD_JUMP1") is played in this frame. False: there is none, or that game isn't linked. */
bool Say(const std::string& moment);

}  // namespace luigi_clips
}  // namespace pce
